#ifndef TRIE_H
#define TRIE_H

#include "types.h"
#include "buffer_pool.h"
#include <string>
#include <vector>
#include <utility>    

class PageTrie {
public:
    explicit PageTrie(BufferPoolManager* bpm);
    
    bool insert(const  string& key, page_id_t record_page_id);
    bool exact_search(const  string& key, page_id_t& out_record_page) const;
    bool prefix_search(const  string& prefix,
                        vector< pair< string, page_id_t>>& results) const;
    page_id_t get_root_id() const { return root_page_id_; }
    bool is_empty() const { return root_page_id_ == INVALID_PAGE; }
private:
    BufferPoolManager* bpm_;
    page_id_t root_page_id_ = INVALID_PAGE;
    page_id_t allocate_new_trie_node();
    page_id_t get_child(page_id_t parent_page, char ch) const;
    page_id_t get_or_create_child(page_id_t parent_page, char ch, bool& created);
    void collect_all_from_node(page_id_t node_page,
                                string current_prefix,
                                vector< pair< string, page_id_t>>& results) const;

    void update_stats_upwards(const  vector<page_id_t>& path);
};

#endif 