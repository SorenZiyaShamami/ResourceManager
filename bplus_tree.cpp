
#include "bplus_tree.h"
#include <cstring>
#include <iostream>
#include <algorithm>
using namespace std;
BPlusTree::BPlusTree(BufferPoolManager* bpm) : bpm_(bpm) {

    root_page_id_ = 0;

    char* raw = bpm_->fetch_page(root_page_id_);
    if (!raw) {
        root_page_id_ = bpm_->disk_->allocate_page();
        raw = bpm_->fetch_page(root_page_id_);
        if (!raw) {
             cerr << "Cannot create initial root page\n";
            root_page_id_ = INVALID_PAGE;
            return;
        }
    }
    auto* root = reinterpret_cast<LeafPage*>(raw);
    root->header.is_leaf   = true;
    root->header.key_count = 0;
    root->header.parent_id = INVALID_PAGE;
    root->next_leaf        = INVALID_PAGE;

    bpm_->unpin_page(root_page_id_, true);
}

BPlusTree::~BPlusTree() {
}

bool BPlusTree::is_leaf(page_id_t pid) const {
    if (pid == INVALID_PAGE) return false;
    char* raw = bpm_->fetch_page(pid);
    if (!raw) return false;
    bool res = reinterpret_cast<PageHeader*>(raw)->is_leaf;
    bpm_->unpin_page(pid, false);
    return res;
}

page_id_t BPlusTree::find_leaf_page(key_typ key) const {
    if (root_page_id_ == INVALID_PAGE) return INVALID_PAGE;

    if (global_stats_.total_keys > 0 &&
        (key < global_stats_.min_key || key > global_stats_.max_key)) {
        return INVALID_PAGE;
    }

    page_id_t current = root_page_id_;

    while (!is_leaf(current)) {
        char* raw = bpm_->fetch_page(current);
        if (!raw) return INVALID_PAGE;

        auto* node = reinterpret_cast<InternalPage*>(raw);
        int i = 0;
        while (i < node->header.key_count && key >= node->keys[i]) {
            ++i;
        }

        page_id_t child = node->children[i];
        bpm_->unpin_page(current, false);
        current = child;
    }

    return current;
}

bool BPlusTree::search(key_typ key, value_t& out_val) const {
    page_id_t leaf_pid = find_leaf_page(key);
    if (leaf_pid == INVALID_PAGE) return false;

    return search_in_leaf(leaf_pid, key, out_val);
}

bool BPlusTree::search_in_leaf(page_id_t leaf_pid, key_typ key, value_t& val) const {
    char* raw = bpm_->fetch_page(leaf_pid);
    if (!raw) return false;

    const auto* leaf = reinterpret_cast<const LeafPage*>(raw);
    int count = leaf->header.key_count;

    for (int i = 0; i < count; ++i) {
        if (leaf->keys[i] == key) {
            val = leaf->values[i];
            bpm_->unpin_page(leaf_pid, false);
            return true;
        }
        if (leaf->keys[i] > key) break;
    }

    bpm_->unpin_page(leaf_pid, false);
    return false;
}

bool BPlusTree::insert(key_typ key, value_t val) {
    if (root_page_id_ == INVALID_PAGE) return false;

    update_global_stats(key);

    page_id_t leaf_pid = find_leaf_page(key);
    if (leaf_pid == INVALID_PAGE) return false;
    value_t dummy;
    if (search(key, dummy)) {
        return false; 
    }

    return insert_into_leaf(leaf_pid, key, val);
}

bool BPlusTree::insert_into_leaf(page_id_t leaf_pid, key_typ key, value_t val) {
    char* raw = bpm_->fetch_page(leaf_pid);
    if (!raw) return false;

    auto* leaf = reinterpret_cast<LeafPage*>(raw);
    int& cnt = leaf->header.key_count;

    if (cnt >= BPLUS_ORDER) {
        bpm_->unpin_page(leaf_pid, false);
        split_leaf_and_propagate(leaf_pid);
        leaf_pid = find_leaf_page(key);
        raw = bpm_->fetch_page(leaf_pid);
        if (!raw) return false;
        leaf = reinterpret_cast<LeafPage*>(raw);
        cnt = leaf->header.key_count;
    }
    int pos = 0;
    while (pos < cnt && leaf->keys[pos] < key) ++pos;
    for (int i = cnt; i > pos; --i) {
        leaf->keys[i]   = leaf->keys[i-1];
        leaf->values[i] = leaf->values[i-1];
    }

    leaf->keys[pos]   = key;
    leaf->values[pos] = val;
    ++cnt;

    bpm_->unpin_page(leaf_pid, true);  
    return true;
}

void BPlusTree::split_leaf_and_propagate(page_id_t leaf_pid) {
    char* raw = bpm_->fetch_page(leaf_pid);
    if (!raw) return;
    auto* old_leaf = reinterpret_cast<LeafPage*>(raw);

    int mid = old_leaf->header.key_count / 2;
    key_typ split_key = old_leaf->keys[mid];

    page_id_t new_leaf_pid = allocate_new_page(true);
    char* new_raw = bpm_->fetch_page(new_leaf_pid);
    if (!new_raw) {
        bpm_->unpin_page(leaf_pid, false);
        return;
    }
    auto* new_leaf = reinterpret_cast<LeafPage*>(new_raw);

    new_leaf->header.is_leaf   = true;
    new_leaf->header.key_count = old_leaf->header.key_count - mid;
    new_leaf->header.parent_id = old_leaf->header.parent_id;
    new_leaf->next_leaf        = old_leaf->next_leaf;

     memcpy(new_leaf->keys,   old_leaf->keys   + mid, sizeof(key_typ)   * new_leaf->header.key_count);
     memcpy(new_leaf->values, old_leaf->values + mid, sizeof(value_t) * new_leaf->header.key_count);

    old_leaf->header.key_count = mid;
    old_leaf->next_leaf = new_leaf_pid;

    bpm_->unpin_page(leaf_pid, true);
    bpm_->unpin_page(new_leaf_pid, true);

    if (old_leaf->header.parent_id == INVALID_PAGE) {
        page_id_t new_root = allocate_new_page(false);
        char* r_raw = bpm_->fetch_page(new_root);
        auto* root = reinterpret_cast<InternalPage*>(r_raw);

        root->header.is_leaf   = false;
        root->header.key_count = 1;
        root->header.parent_id = INVALID_PAGE;
        root->keys[0]     = split_key;
        root->children[0] = leaf_pid;
        root->children[1] = new_leaf_pid;

        bpm_->unpin_page(new_root, true);

 
        raw = bpm_->fetch_page(leaf_pid);
        reinterpret_cast<LeafPage*>(raw)->header.parent_id = new_root;
        bpm_->unpin_page(leaf_pid, true);

        new_raw = bpm_->fetch_page(new_leaf_pid);
        reinterpret_cast<LeafPage*>(new_raw)->header.parent_id = new_root;
        bpm_->unpin_page(new_leaf_pid, true);

        set_root(new_root);
    } else {
        insert_key_to_internal(old_leaf->header.parent_id, split_key, new_leaf_pid);
    }
}

void BPlusTree::insert_key_to_internal(page_id_t parent_pid, key_typ key, page_id_t new_child_pid)
{
    char* raw = bpm_->fetch_page(parent_pid);
    if (!raw) return;
    auto* node = reinterpret_cast<InternalPage*>(raw);

    int& cnt = node->header.key_count;


    if (cnt >= BPLUS_ORDER)
    {
        bpm_->unpin_page(parent_pid, false);

   
        split_internal_and_propagate(parent_pid);
        page_id_t current_parent = node->header.parent_id;  
        if (current_parent == INVALID_PAGE)
        {
            
            page_id_t new_parent = find_internal_parent_for_key(key);
            if (new_parent == INVALID_PAGE) return;
            insert_key_to_internal(new_parent, key, new_child_pid);
            return;
        }

        insert_key_to_internal(current_parent, key, new_child_pid);
        return;
    }


    int pos = 0;
    while (pos < cnt && node->keys[pos] < key) ++pos;


    for (int i = cnt; i > pos; --i)
    {
        node->keys[i] = node->keys[i - 1];
    }
    for (int i = cnt + 1; i > pos + 1; --i)
    {
        node->children[i] = node->children[i - 1];
    }

    node->keys[pos]         = key;
    node->children[pos + 1] = new_child_pid;
    ++cnt;

    bpm_->unpin_page(parent_pid, true);
}

void BPlusTree::split_internal_and_propagate(page_id_t internal_pid)
{
    char* raw = bpm_->fetch_page(internal_pid);
    if (!raw) return;
    auto* old_node = reinterpret_cast<InternalPage*>(raw);

    int mid = old_node->header.key_count / 2;
    key_typ split_key = old_node->keys[mid];

    page_id_t new_internal_pid = allocate_new_page(false);
    char* new_raw = bpm_->fetch_page(new_internal_pid);
    if (!new_raw)
    {
        bpm_->unpin_page(internal_pid, false);
        return;
    }
    auto* new_node = reinterpret_cast<InternalPage*>(new_raw);

    new_node->header.is_leaf   = false;
    new_node->header.key_count = old_node->header.key_count - mid - 1;
    new_node->header.parent_id = old_node->header.parent_id;
     memcpy(new_node->keys,     old_node->keys     + mid + 1,
                sizeof(key_typ)   * new_node->header.key_count);
     memcpy(new_node->children, old_node->children + mid + 1,
                sizeof(page_id_t) * (new_node->header.key_count + 1));
    old_node->header.key_count = mid;

    bpm_->unpin_page(internal_pid, true);
    bpm_->unpin_page(new_internal_pid, true);
    page_id_t parent = old_node->header.parent_id;

    if (parent == INVALID_PAGE)
    {
        page_id_t new_root = allocate_new_page(false);
        char* r_raw = bpm_->fetch_page(new_root);
        auto* root = reinterpret_cast<InternalPage*>(r_raw);

        root->header.is_leaf   = false;
        root->header.key_count = 1;
        root->header.parent_id = INVALID_PAGE;
        root->keys[0]          = split_key;
        root->children[0]      = internal_pid;
        root->children[1]      = new_internal_pid;

        bpm_->unpin_page(new_root, true);
        char* left_raw = bpm_->fetch_page(internal_pid);
        reinterpret_cast<InternalPage*>(left_raw)->header.parent_id = new_root;
        bpm_->unpin_page(internal_pid, true);

        char* right_raw = bpm_->fetch_page(new_internal_pid);
        reinterpret_cast<InternalPage*>(right_raw)->header.parent_id = new_root;
        bpm_->unpin_page(new_internal_pid, true);

        set_root(new_root);
    }
    else
    {
        insert_key_to_internal(parent, split_key, new_internal_pid);
    }
}

page_id_t BPlusTree::allocate_new_page(bool is_leaf) {
    page_id_t pid = bpm_->disk_->allocate_page();
    char* raw = bpm_->fetch_page(pid);
    if (!raw) return INVALID_PAGE;

    auto* h = reinterpret_cast<PageHeader*>(raw);
    h->is_leaf     = is_leaf;
    h->key_count   = 0;
    h->parent_id   = INVALID_PAGE;

    bpm_->unpin_page(pid, true);
    return pid;
}

void BPlusTree::set_root(page_id_t new_root) {
    root_page_id_ = new_root;
}

bool BPlusTree::range_query(key_typ low, key_typ high,
                             vector< pair<key_typ, value_t>>& results) const {
    page_id_t leaf = find_leaf_page(low);
    if (leaf == INVALID_PAGE) return false;

    collect_range_from_leaf(leaf, low, high, results);
    return true;
}

void BPlusTree::collect_range_from_leaf(page_id_t start_leaf, key_typ low, key_typ high,
                                         vector< pair<key_typ, value_t>>& results) const {
    page_id_t current = start_leaf;

    while (current != INVALID_PAGE) {
        char* raw = bpm_->fetch_page(current);
        if (!raw) break;

        const auto* leaf = reinterpret_cast<const LeafPage*>(raw);

        bool stop = false;
        for (int i = 0; i < leaf->header.key_count; ++i) {
            key_typ k = leaf->keys[i];
            if (k < low) continue;
            if (k > high) {
                stop = true;
                break;
            }
            results.emplace_back(k, leaf->values[i]);
        }

        page_id_t next = leaf->next_leaf;
        bpm_->unpin_page(current, false);

        if (stop) break;
        current = next;
    }
}

void BPlusTree::update_global_stats(key_typ key) {
    if (global_stats_.total_keys == 0) {
        global_stats_.min_key = global_stats_.max_key = key;
    } else {
        global_stats_.min_key =  min(global_stats_.min_key, key);
        global_stats_.max_key =  max(global_stats_.max_key, key);
    }
    ++global_stats_.total_keys;

    if (global_stats_.max_key > global_stats_.min_key) {
        global_stats_.density = static_cast<float>(global_stats_.total_keys) /
                                (global_stats_.max_key - global_stats_.min_key + 1.0f);
    }
}

page_id_t BPlusTree::find_internal_parent_for_key(key_typ key) const
{
    if (root_page_id_ == INVALID_PAGE) return INVALID_PAGE;

    page_id_t current = root_page_id_;

    while (!is_leaf(current))
    {
        char* raw = bpm_->fetch_page(current);
        if (!raw) return INVALID_PAGE;

        const auto* node = reinterpret_cast<const InternalPage*>(raw);

        int i = 0;
        while (i < node->header.key_count && key >= node->keys[i]) ++i;

        page_id_t child = node->children[i];
        bpm_->unpin_page(current, false);

        if (is_leaf(child))
        {
            return current;
        }

        current = child;
    }

    return INVALID_PAGE; 
}