
#ifndef BUFFER_POOL_H
#define BUFFER_POOL_H

#include "types.h"
#include "disk.h"
#include <vector>
#include <unordered_map>
#include <list>
#include <mutex>
#include <cstdint>
using namespace std;
struct Frame {
    frame_id_t  frame_id    = -1;               
    page_id_t   page_id     = INVALID_PAGE;     
    bool        dirty       = false;            
    int         pin_count   = 0;               
    char        data[PAGE_SIZE]{};             
};

class BufferPoolManager {
public:
    SimulatedDisk* disk_;   
    explicit BufferPoolManager(SimulatedDisk* disk, int pool_size = MAX_FRAMES);
    ~BufferPoolManager() { flush_all_dirty_pages(); };
    char* fetch_page(page_id_t page_id);
    bool unpin_page(page_id_t page_id, bool is_dirty);
    int flush_all_dirty_pages();
    int get_hit_count()  const { return hit_count_; }
    int get_miss_count() const { return miss_count_; }
    int get_frame_count() const { return static_cast<int>(frames_.size()); }
    int get_pinned_count() const;
    void print_lru_status() const;

private:
    
    frame_id_t find_victim();
    frame_id_t allocate_frame(page_id_t page_id);
    void evict_frame(frame_id_t fid);
    void update_lru(page_id_t page_id);

    
private:
                               
     vector<Frame> frames_;                     
     unordered_map<page_id_t, frame_id_t> page_table_;  
     list<page_id_t> lru_list_;
     unordered_map<page_id_t,  list<page_id_t>::iterator> lru_map_;
    int hit_count_  = 0;
    int miss_count_ = 0;

};

#endif 