
#ifndef DISK_H
#define DISK_H

#include "types.h"
#include <string>
#include <fstream>
using namespace std;
class SimulatedDisk {
public:
    explicit SimulatedDisk(const  string& filename = "disk.img");

    ~SimulatedDisk();
    bool read_page(page_id_t page_id, char* buffer);
    bool write_page(page_id_t page_id, const char* buffer);
    page_id_t allocate_page();
    page_id_t get_page_count() const { return next_page_id_; }

private:
     fstream file_;
    page_id_t next_page_id_ = 0;
     string filename_;
};

#endif 