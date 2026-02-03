#include "types.h"
#include "disk.h"
#include "buffer_pool.h"
#include "bplus_tree.h"
#include "trie.h"
#include <sstream>
#include <vector>
#include <string>
#include <cstdint>
#include <iostream>
#include <algorithm>
using namespace std;

struct FullLogRecord {
     string event_type;
     string resource_name;
    uint32_t resource_id;
    uint64_t timestamp;
};


class CMSEPageEngine {
private:
    SimulatedDisk disk_;
    BufferPoolManager bpm_;
    BPlusTree bpt_timestamp_;  
    BPlusTree bpt_resource_id_;  
    PageTrie trie_resource_name_; 
    PageTrie trie_event_type_; 

    page_id_t store_record(const FullLogRecord& rec) {
        page_id_t pid = bpm_.disk_->allocate_page();
        char* raw = bpm_.fetch_page(pid);
        if (!raw) return INVALID_PAGE;
         ostringstream oss;
        oss << rec.event_type << "|" << rec.resource_name << "|"
            << rec.resource_id << "|" << rec.timestamp;
         string serialized = oss.str();
        if (serialized.size() >= PAGE_SIZE - 1) {
            bpm_.unpin_page(pid, false);
            return INVALID_PAGE; 
        }

         memcpy(raw, serialized.c_str(), serialized.size() + 1);
        bpm_.unpin_page(pid, true);
        return pid;
    }

    FullLogRecord load_record(page_id_t pid) {
        FullLogRecord rec;
        char* raw = bpm_.fetch_page(pid);
        if (!raw) return rec;

         string serialized(raw);
         istringstream iss(serialized);
         string token;
         getline(iss, rec.event_type, '|');
         getline(iss, rec.resource_name, '|');
        iss >> rec.resource_id;
        iss.ignore(); 
        iss >> rec.timestamp;

        bpm_.unpin_page(pid, false);
        return rec;
    }

     string format_record(const FullLogRecord& rec) const {
         ostringstream oss;
        oss << rec.event_type << " " << rec.resource_name << " "
            << rec.resource_id << " " << rec.timestamp;
        return oss.str();
    }

public:
    CMSEPageEngine( string file_path) : disk_(file_path), bpm_(&disk_), bpt_timestamp_(&bpm_),
        bpt_resource_id_(&bpm_), trie_resource_name_(&bpm_),
        trie_event_type_(&bpm_) {}
    void insert(const  string& input) {
         istringstream iss(input);
         string event, name;
        uint32_t id;
        uint64_t ts;
        if (!(iss >> event >> name >> id >> ts)) {
             cerr << "Invalid insert format\n";
            return;
        }

        FullLogRecord rec{ event, name, id, ts };
        page_id_t rec_pid = store_record(rec);
        if (rec_pid == INVALID_PAGE) {
             cerr << "Failed to store record\n";
            return;
        }
        bpt_timestamp_.insert(ts, rec_pid);
        bpt_resource_id_.insert(id, rec_pid);  

        trie_resource_name_.insert(name, rec_pid);
        trie_event_type_.insert(event, rec_pid);
    }
     vector< string> search_timestamp(uint64_t ts) {
         vector< string> res;
        value_t val;
        if (bpt_timestamp_.search(ts, val)) {
            FullLogRecord rec = load_record(val);
            res.push_back(format_record(rec));
        }
        return res;
    }
     vector< string> range_search_timestamp(uint64_t low, uint64_t high) {
         vector< string> res;
         vector< pair<key_typ, value_t>> range_res;
        bpt_timestamp_.range_query(low, high, range_res);

        for (const auto& p : range_res) {
            FullLogRecord rec = load_record(p.second);
            res.push_back(format_record(rec));
        }
        return res;
    }
     vector< string> search_resource_id(uint32_t id) {
         vector< string> res;
        value_t val;
        if (bpt_resource_id_.search(static_cast<key_typ>(id), val)) {
            FullLogRecord rec = load_record(val);
            res.push_back(format_record(rec));
        }
        return res;
    }

     vector< string> range_search_resource_id(uint32_t low, uint32_t high)  {
         vector< string> res;
         vector< pair<key_typ, value_t>> range_res;
        bpt_resource_id_.range_query(static_cast<key_typ>(low), static_cast<key_typ>(high), range_res);

        for (const auto& p : range_res) {
            FullLogRecord rec = load_record(p.second);
            res.push_back(format_record(rec));
        }
        return res;
    }
     vector< string> exact_search_string(const  string& field, const  string& value) {
         vector< string> res;
        page_id_t rec_pid;
        const PageTrie* trie = (field == "resource_name") ? &trie_resource_name_ : &trie_event_type_;
        if (trie->exact_search(value, rec_pid)) {
            FullLogRecord rec = load_record(rec_pid);
            res.push_back(format_record(rec));
        }
        return res;
    }
     vector< string> prefix_search_string(const  string& field, const  string& prefix) {
         vector< string> res;
         vector< pair< string, page_id_t>> trie_res;
        const PageTrie* trie = (field == "resource_name") ? &trie_resource_name_ : &trie_event_type_;
        trie->prefix_search(prefix, trie_res);

        for (const auto& p : trie_res) {
            FullLogRecord rec = load_record(p.second);
            res.push_back(format_record(rec));
        }
        return res;
    }
};






