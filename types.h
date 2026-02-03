#ifndef TYPES_H
#define TYPES_H
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <list>


constexpr int PAGE_SIZE          = 4096;
constexpr int MAX_FRAMES         = 256;          
constexpr int INVALID_PAGE       = -1;
constexpr int INVALID_VERSION    = -1;
constexpr int BPLUS_ORDER        = 100;         
constexpr int TRIE_ALPHABET_SIZE = 64;           


using page_id_t      = int32_t;
using frame_id_t     = int32_t;
using version_id_t   = int32_t;

using key_typ        = uint64_t;   
using value_t        = int32_t;  


struct PageHeader {
    bool      is_leaf       = false;
    int       key_count     = 0;
    page_id_t parent_id     = INVALID_PAGE;
};


struct InternalPage {
    PageHeader header;
    key_typ      keys[BPLUS_ORDER];
    page_id_t  children[BPLUS_ORDER + 1];
};

struct LeafPage {
    PageHeader header;
    key_typ      keys[BPLUS_ORDER];
    value_t    values[BPLUS_ORDER];
    page_id_t  next_leaf = INVALID_PAGE;
};

struct IndexStatistics {
    key_typ     min_key   = 0;
    key_typ     max_key   = 0;
    uint64_t  total_keys = 0;
    float     density   = 0.0f;
};

struct TrieNodeStats {
    uint32_t subtree_size     = 0;     
    uint32_t terminal_count   = 0;     
    char     min_char         = 127;   
    char     max_char         = 0;     
};

struct TrieNodePage {
    PageHeader     header;
    bool           is_terminal        = false;
    page_id_t      record_page_id     = INVALID_PAGE;   

    TrieNodeStats  stats;

    page_id_t      children[TRIE_ALPHABET_SIZE]{};
  
};

inline int char_to_index(char c) {
    if (c >= 'a' && c <= 'z') return c - 'a';
    if (c >= 'A' && c <= 'Z') return 26 + (c - 'A');
    if (c >= '0' && c <= '9') return 52 + (c - '0');
    if (c == '_') return 62;
    if (c == '-') return 63;
    return -1;  
}

inline char index_to_char(int idx) {
    if (idx < 26) return 'a' + idx;
    if (idx < 52) return 'A' + (idx - 26);
    if (idx < 62) return '0' + (idx - 52);
    if (idx == 62) return '_';
    if (idx == 63) return '-';
    return '?';
}

struct VersionInfo {
    version_id_t   id;
    page_id_t      root_page_id;
    version_id_t   parent_version = INVALID_VERSION;
};


#endif 