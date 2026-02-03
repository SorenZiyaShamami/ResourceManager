#include "disk.h"
#include <iostream>
#include <cstring>
#include <cerrno>
#include <system_error>
using namespace std;
SimulatedDisk::SimulatedDisk(const  string& filename)
    : filename_(filename), next_page_id_(0)
{
     cout << "Disk Opening/creating: " << filename <<  endl;
    file_.open(filename,  ios::in |  ios::out |  ios::binary);

    if (!file_.is_open()) {
         cout << "Disk File not found creating new file..." <<  endl;
        file_.open(filename,  ios::out |  ios::binary |  ios::trunc);
        if (!file_.is_open()) {
             cerr << "Disk ERROR Cannot create file: " << filename
                <<   endl;
            return;
        }
        char zero[PAGE_SIZE] = { 0 };
        file_.write(zero, PAGE_SIZE);
        if (!file_.good()) {
             cerr << "Disk ERROR Failed to write initial page after creation\n";
            file_.close();
            return;
        }
        file_.flush();
        file_.close();

         cout << "Disk Initial page written, reopening for r/w..." <<  endl;
        file_.open(filename,  ios::in |  ios::out |  ios::binary);
        if (!file_.is_open()) {
             cerr << "Disk ERROR Cannot reopen file after creation\n";
            return;
        }

        next_page_id_ = 1; 
    }
    else {
        file_.seekg(0,  ios::end);
         streampos size = file_.tellg();
        if (size == 0) {
             cerr << "Disk WARNING File exists but is empty\n";
        }
        next_page_id_ = static_cast<page_id_t>(size / PAGE_SIZE);
         cout << "Disk Existing file, size = " << size
            << " bytes, pages = " << next_page_id_ <<  endl;
    }

    if (!file_.good()) {
         cerr << "Disk File in bad state after init\n";
    }
}

SimulatedDisk::~SimulatedDisk() {
    if (file_.is_open()) {
        file_.flush();
        file_.close();
         cout << "Disk Closed file: " << filename_ <<  endl;
    }
}

bool SimulatedDisk::read_page(page_id_t page_id, char* buffer) {
    if (page_id < 0 || !file_.is_open() || !buffer) return false;

     streampos offset = static_cast< streampos>(page_id) * PAGE_SIZE;
    file_.seekg(offset,  ios::beg);

    if (!file_.good()) {
         cerr << "Disk seekg failed for page " << page_id <<  endl;
        return false;
    }

    file_.read(buffer, PAGE_SIZE);
    if (file_.gcount() != PAGE_SIZE) {
         cerr << "Disk read incomplete for page " << page_id
            << " (read " << file_.gcount() << " bytes)\n";
        return false;
    }

    return true;
}

bool SimulatedDisk::write_page(page_id_t page_id, const char* buffer) {
    if (page_id < 0 || !file_.is_open() || !buffer) return false;

     streampos offset = static_cast< streampos>(page_id) * PAGE_SIZE;
    file_.seekp(offset,  ios::beg);

    if (!file_.good()) {
         cerr << "Disk seekp failed for page " << page_id <<  endl;
        return false;
    }

    file_.write(buffer, PAGE_SIZE);
    if (!file_.good()) {
         cerr << "Disk write failed for page " << page_id <<  endl;
        return false;
    }

    file_.flush();
    return true;
}

page_id_t SimulatedDisk::allocate_page() {
    if (!file_.is_open()) {
         cerr << "Disk allocate_page: file not open\n";
        return INVALID_PAGE;
    }

     streampos end_pos;
    file_.seekp(0,  ios::end);
    end_pos = file_.tellp();

    if (end_pos % PAGE_SIZE != 0) {
         cerr << "Disk WARNING File size not multiple of PAGE_SIZE, padding...\n";
        char pad[PAGE_SIZE] = { 0 };
        file_.write(pad, PAGE_SIZE - (end_pos % PAGE_SIZE));
    }

    char zero[PAGE_SIZE] = { 0 };
    file_.write(zero, PAGE_SIZE);
    if (!file_.good()) {
         cerr << "Disk allocate_page: failed to write page " << next_page_id_
            <<  endl;
        return INVALID_PAGE;
    }

    file_.flush();

    page_id_t new_id = next_page_id_;
    next_page_id_++;

    return new_id;
}