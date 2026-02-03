
#ifndef BPLUS_TREE_H
#define BPLUS_TREE_H

#include "types.h"
#include "buffer_pool.h"
#include <vector>
#include <utility>      
#include <cstdint>
using namespace std;
class BPlusTree {
public:
    explicit BPlusTree(BufferPoolManager* bpm);
    ~BPlusTree();

    bool insert(key_typ key, value_t val);
    bool search(key_typ key, value_t& out_val) const;
    bool range_query(key_typ low, key_typ high,
                      vector< pair<key_typ, value_t>>& results) const;
    page_id_t get_root_id() const { return root_page_id_; }

    const IndexStatistics& get_global_stats() const { return global_stats_; }

    bool is_empty() const { return root_page_id_ == INVALID_PAGE; }

private:

    BufferPoolManager* bpm_;
    page_id_t root_page_id_ = INVALID_PAGE;
    IndexStatistics global_stats_;

    bool is_leaf(page_id_t pid) const;
    page_id_t find_leaf_page(key_typ key) const;
    bool search_in_leaf(page_id_t leaf_pid, key_typ key, value_t& val) const;
    bool insert_into_leaf(page_id_t leaf_pid, key_typ key, value_t val);
    void split_leaf_and_propagate(page_id_t leaf_pid);
    void insert_key_to_internal(page_id_t parent_pid, key_typ key, page_id_t new_child_pid);
    void split_internal_and_propagate(page_id_t internal_pid);
    void collect_range_from_leaf(page_id_t start_leaf, key_typ low, key_typ high,
                                  vector< pair<key_typ, value_t>>& results) const;
    void update_global_stats(key_typ key);

    page_id_t allocate_new_page(bool is_leaf);
    void set_root(page_id_t new_root);
    
    page_id_t find_internal_parent_for_key(key_typ key) const;
};

#endif 