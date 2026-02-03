
#include "buffer_pool.h"
#include <iostream>
#include <algorithm>
using namespace std;
BufferPoolManager::BufferPoolManager(SimulatedDisk* disk, int pool_size)
    : disk_(disk)
{
    if (pool_size <= 0) {
        pool_size = MAX_FRAMES;
    }

    frames_.resize(pool_size);
    for (int i = 0; i < pool_size; ++i) {
        frames_[i].frame_id = i;
        frames_[i].page_id  = INVALID_PAGE;
        frames_[i].dirty    = false;
        frames_[i].pin_count = 0;

    }
}
char* BufferPoolManager::fetch_page(page_id_t page_id)
{

    if (page_id < 0) {
        return nullptr;
    }


    auto it = page_table_.find(page_id);
    if (it != page_table_.end()) {

        frame_id_t fid = it->second;
        Frame& frame = frames_[fid];

        ++frame.pin_count;
        update_lru(page_id);

        ++hit_count_;
        return frame.data;
    }


    ++miss_count_;

    frame_id_t fid = allocate_frame(page_id);
    if (fid == -1) {
         cerr << "Cannot allocate frame for page " << page_id <<  endl;
        return nullptr;
    }

    Frame& frame = frames_[fid];

    if (!disk_->read_page(page_id, frame.data)) {
         cerr << "Failed to read page " << page_id << " from disk" <<  endl;
        frame.page_id = INVALID_PAGE;
        return nullptr;
    }
    frame.page_id   = page_id;
    frame.dirty     = false;
    frame.pin_count = 1;
    page_table_[page_id] = fid;
    lru_list_.push_front(page_id);
    lru_map_[page_id] = lru_list_.begin();

    return frame.data;
}

bool BufferPoolManager::unpin_page(page_id_t page_id, bool is_dirty)
{

    auto it = page_table_.find(page_id);
    if (it == page_table_.end()) {
        return false;
    }

    frame_id_t fid = it->second;
    Frame& frame = frames_[fid];

    if (frame.pin_count <= 0) {
         cerr << "Warning: unpin_page called on unpinned page " << page_id <<  endl;
        return false;
    }

    --frame.pin_count;
    if (is_dirty) {
        frame.dirty = true;
    }

    return true;
}

int BufferPoolManager::flush_all_dirty_pages()
{

    int written = 0;

    for (auto& frame : frames_) {
        if (frame.page_id != INVALID_PAGE && frame.dirty && frame.pin_count == 0) {
            if (disk_->write_page(frame.page_id, frame.data)) {
                frame.dirty = false;
                ++written;
            } else {
                 cerr << "Failed to write back page " << frame.page_id <<  endl;
            }
        }
    }

    return written;
}

int BufferPoolManager::get_pinned_count() const
{
    int count = 0;
    for (const auto& frame : frames_) {
        if (frame.pin_count > 0) ++count;
    }
    return count;
}

void BufferPoolManager::print_lru_status() const
{
     cout << "LRU list (MRU -> LRU): ";
    for (auto it = lru_list_.begin(); it != lru_list_.end(); ++it) {
         cout << *it << " ";
    }
     cout << "\n";
}

void BufferPoolManager::update_lru(page_id_t page_id)
{
    auto map_it = lru_map_.find(page_id);
    if (map_it == lru_map_.end()) return;
    lru_list_.erase(map_it->second);
    lru_list_.push_front(page_id);
    lru_map_[page_id] = lru_list_.begin();
}

frame_id_t BufferPoolManager::allocate_frame(page_id_t page_id)
{

    for (auto& frame : frames_) {
        if (frame.pin_count == 0 && frame.page_id == INVALID_PAGE) {
            return frame.frame_id;
        }
    }

    frame_id_t victim_fid = find_victim();
    if (victim_fid == -1) {
         cerr << "No available frame and no evictable frame found" <<  endl;
        return -1;
    }

    evict_frame(victim_fid);
    return victim_fid;
}
frame_id_t BufferPoolManager::find_victim()
{

    while (!lru_list_.empty()) {
        page_id_t victim_page = lru_list_.back();
        auto it = page_table_.find(victim_page);
        if (it == page_table_.end()) {
            lru_list_.pop_back();
            continue;
        }

        frame_id_t fid = it->second;
        if (frames_[fid].pin_count == 0) {
            return fid;
        }

        lru_list_.pop_back();
        lru_list_.push_front(victim_page);
        lru_map_[victim_page] = lru_list_.begin();
    }

    return -1; 
}

void BufferPoolManager::evict_frame(frame_id_t fid)
{
    Frame& frame = frames_[fid];

    if (frame.dirty && frame.page_id != INVALID_PAGE) {
        if (!disk_->write_page(frame.page_id, frame.data)) {
             cerr << "Failed to write back page " << frame.page_id << " during eviction" <<  endl;
            
        }
        frame.dirty = false;
    }
    if (frame.page_id != INVALID_PAGE) {
        page_table_.erase(frame.page_id);
        lru_list_.erase(lru_map_[frame.page_id]);
        lru_map_.erase(frame.page_id);
    }

    frame.page_id = INVALID_PAGE;
    frame.dirty   = false;
}