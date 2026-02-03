#include "trie.h"
#include <cstring>
#include <iostream>
#include <algorithm>
using namespace std;

PageTrie::PageTrie(BufferPoolManager* bpm) : bpm_(bpm) {
    root_page_id_ = bpm_->disk_->allocate_page();
    if (root_page_id_ == INVALID_PAGE) {
         cerr << "Failed to allocate root page for Trie\n";
        root_page_id_ = INVALID_PAGE;
        return;
    }

    char* raw = bpm_->fetch_page(root_page_id_);
    if (!raw) {
         cerr << "Failed to fetch root page\n";
        root_page_id_ = INVALID_PAGE;
        return;
    }

    auto* root = reinterpret_cast<TrieNodePage*>(raw);
    root->header.is_leaf       = false;
    root->header.key_count     = 0;
    root->header.parent_id     = INVALID_PAGE;
    root->is_terminal          = false;
    root->record_page_id       = INVALID_PAGE;
    root->stats                = {0, 0, 127, 0};   

     fill( begin(root->children),  end(root->children), INVALID_PAGE);

    bpm_->unpin_page(root_page_id_, true);
}

page_id_t PageTrie::allocate_new_trie_node() {
    page_id_t pid = bpm_->disk_->allocate_page();
    if (pid == INVALID_PAGE) return INVALID_PAGE;

    char* raw = bpm_->fetch_page(pid);
    if (!raw) return INVALID_PAGE;

    auto* node = reinterpret_cast<TrieNodePage*>(raw);
    node->header.is_leaf       = false;
    node->header.key_count     = 0;
    node->header.parent_id     = INVALID_PAGE;
    node->is_terminal          = false;
    node->record_page_id       = INVALID_PAGE;
    node->stats                = {0, 0, 127, 0};   

     fill( begin(node->children),  end(node->children), INVALID_PAGE);

    bpm_->unpin_page(pid, true);
    return pid;
}

page_id_t PageTrie::get_child(page_id_t parent_page, char ch) const {
    int idx = char_to_index(ch);
    if (idx < 0) return INVALID_PAGE;

    char* raw = bpm_->fetch_page(parent_page);
    if (!raw) return INVALID_PAGE;

    const auto* node = reinterpret_cast<const TrieNodePage*>(raw);
    page_id_t child = node->children[idx];

    bpm_->unpin_page(parent_page, false);
    return child;
}
page_id_t PageTrie::get_or_create_child(page_id_t parent_page, char ch, bool& created) {
    created = false;
    int idx = char_to_index(ch);
    if (idx < 0) return INVALID_PAGE;

    char* raw = bpm_->fetch_page(parent_page);
    if (!raw) return INVALID_PAGE;

    auto* node = reinterpret_cast<TrieNodePage*>(raw);
    page_id_t& child_ref = node->children[idx];

    if (child_ref == INVALID_PAGE) {
        child_ref = allocate_new_trie_node();
        if (child_ref != INVALID_PAGE) {
            
            char* child_raw = bpm_->fetch_page(child_ref);
            if (child_raw) {
                reinterpret_cast<TrieNodePage*>(child_raw)->header.parent_id = parent_page;
                bpm_->unpin_page(child_ref, true);
            }
            created = true;
        }
    }

    bpm_->unpin_page(parent_page, true);  
    return child_ref;
}

bool PageTrie::insert(const  string& key, page_id_t record_page_id) {
    if (root_page_id_ == INVALID_PAGE || key.empty()) return false;

     vector<page_id_t> path;
    path.reserve(key.length() + 1);
    path.push_back(root_page_id_);

    page_id_t current = root_page_id_;

    for (char ch : key) {
        bool created;
        page_id_t next = get_or_create_child(current, ch, created);
        if (next == INVALID_PAGE) return false;
        current = next;
        path.push_back(current);
    }

    char* raw = bpm_->fetch_page(current);
    if (!raw) return false;

    auto* node = reinterpret_cast<TrieNodePage*>(raw);

    if (node->is_terminal) {
        bpm_->unpin_page(current, false);
        return false; 
    }

    node->is_terminal     = true;
    node->record_page_id  = record_page_id;
    node->stats.terminal_count = 1;
    node->stats.subtree_size   = 1;
    node->stats.min_char       = 127;
    node->stats.max_char       = 0;

    bpm_->unpin_page(current, true);
    update_stats_upwards(path);

    return true;
}

bool PageTrie::exact_search(const  string& key, page_id_t& out_record_page) const {
    if (root_page_id_ == INVALID_PAGE || key.empty()) return false;

    page_id_t current = root_page_id_;

    for (char ch : key) {
        page_id_t next = get_child(current, ch);
        if (next == INVALID_PAGE) return false;
        current = next;
    }

    char* raw = bpm_->fetch_page(current);
    if (!raw) return false;

    const auto* node = reinterpret_cast<const TrieNodePage*>(raw);
    bool found = node->is_terminal;
    if (found) {
        out_record_page = node->record_page_id;
    }

    bpm_->unpin_page(current, false);
    return found;
}
bool PageTrie::prefix_search(const  string& prefix,
                              vector< pair< string, page_id_t>>& results) const {
    if (root_page_id_ == INVALID_PAGE) return false;

    page_id_t current = root_page_id_;

    for (char ch : prefix) {
        page_id_t next = get_child(current, ch);
        if (next == INVALID_PAGE) return true; 
        char* n_raw = bpm_->fetch_page(next);
        if (n_raw) {
            const auto* node = reinterpret_cast<const TrieNodePage*>(n_raw);
            if (node->stats.subtree_size == 0) {
                bpm_->unpin_page(next, false);
                return true; 
            }
            bpm_->unpin_page(next, false);
        }

        current = next;
    }
    collect_all_from_node(current, prefix, results);
    return true;
}
void PageTrie::collect_all_from_node(page_id_t node_page,
                                      string current_prefix,
                                      vector< pair< string, page_id_t>>& results) const {
    char* raw = bpm_->fetch_page(node_page);
    if (!raw) return;

    const auto* node = reinterpret_cast<const TrieNodePage*>(raw);
    if (node->is_terminal) {
        results.emplace_back(current_prefix, node->record_page_id);
    }
    for (int i = 0; i < TRIE_ALPHABET_SIZE; ++i) {
        page_id_t child = node->children[i];
        if (child != INVALID_PAGE) {
            char* c_raw = bpm_->fetch_page(child);
            if (c_raw) {
                const auto* c_node = reinterpret_cast<const TrieNodePage*>(c_raw);
                if (c_node->stats.subtree_size > 0) {
                    char ch = index_to_char(i);
                    collect_all_from_node(child, current_prefix + ch, results);
                }
                bpm_->unpin_page(child, false);
            }
        }
    }

    bpm_->unpin_page(node_page, false);
}

void PageTrie::update_stats_upwards(const  vector<page_id_t>& path) {
    for (int i = static_cast<int>(path.size()) - 1; i >= 0; --i) {
        page_id_t pid = path[i];
        char* raw = bpm_->fetch_page(pid);
        if (!raw) continue;

        auto* node = reinterpret_cast<TrieNodePage*>(raw);

        uint32_t new_subtree   = node->is_terminal ? 1 : 0;
        uint32_t new_terminal  = node->is_terminal ? 1 : 0;

        char new_min = 127;
        char new_max = 0;

        bool has_valid_child = false;

        for (int j = 0; j < TRIE_ALPHABET_SIZE; ++j) {
            page_id_t cpid = node->children[j];
            if (cpid != INVALID_PAGE) {
                char ch = index_to_char(j);

                if (ch < new_min) new_min = ch;
                if (ch > new_max) new_max = ch;

                char* c_raw = bpm_->fetch_page(cpid);
                if (c_raw) {
                    const auto* child = reinterpret_cast<const TrieNodePage*>(c_raw);
                    new_subtree   += child->stats.subtree_size;
                    new_terminal  += child->stats.terminal_count;

                    if (child->stats.subtree_size > 0) {
                        has_valid_child = true;
                        if (child->stats.min_char < new_min) new_min = child->stats.min_char;
                        if (child->stats.max_char > new_max) new_max = child->stats.max_char;
                    }

                    bpm_->unpin_page(cpid, false);
                }
            }
        }

        if (!has_valid_child && !node->is_terminal) {
            new_min = 127;
            new_max = 0;
        }

        bool changed = (node->stats.subtree_size   != new_subtree)   ||
                       (node->stats.terminal_count != new_terminal)  ||
                       (node->stats.min_char       != new_min)       ||
                       (node->stats.max_char       != new_max);

        node->stats.subtree_size   = new_subtree;
        node->stats.terminal_count = new_terminal;
        node->stats.min_char       = new_min;
        node->stats.max_char       = new_max;

        bpm_->unpin_page(pid, changed);
    }
}