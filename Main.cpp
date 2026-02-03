#include <iostream>
#include <sstream>
#include <string>
#include <iomanip>
#include "disk.h"
#include "buffer_pool.h"
#include "bplus_tree.h"
#include "trie.h"
#include "Engine.cpp"  
using namespace std;
int main() {
    CMSEPageEngine engine ("image.img");

    

     string line;
    while (true) {
        
         cout << "> ";
         getline( cin, line);

        if (line == "help") {
             cout << " _______help__________ \n";
             cout << "prompts:\n";
             cout << "  insert event_type resource_name resource_id timestamp\n";
             cout << "  search field value\n";
             cout << "      field can be: timestamp / resource_id / resource_name / event_type\n";
             cout << "  range_search field low high\n";
             cout << "      field can be: timestamp / resource_id\n";
             cout << "  prefix_search field prefix\n";
             cout << "      field can be: resource_name / event_type\n";
             cout << "  exit \n\n";
        }

        if (line.empty()) continue;

         istringstream iss(line);
         string command;
        iss >> command;

        if (command == "exit" || command == "quit" || command == "q") {
            
            break;
        }

        if (command == "insert") {
             string event, name;
            uint32_t rid;
            uint64_t ts;

            if (!(iss >> event >> name >> rid >> ts)) {
                 cout << "invalied format\n";
               
                continue;
            }

            engine.insert(event + " " + name + " " +  to_string(rid) + " " +  to_string(ts));
             cout << "done succesfully.\n";
            continue;
        }

        if (command == "search") {
             string field, value;
            if (!(iss >> field >> value)) {
                 cout << "invalied format\n";
                continue;
            }

             vector< string> results;

            if (field == "timestamp") {
                uint64_t ts =  stoull(value);
                results = engine.search_timestamp(ts);
            }
            else if (field == "resource_id") {
                uint32_t id =  stoul(value);
                results = engine.search_resource_id(id);
            }
            else if (field == "resource_name" || field == "event_type") {
                results = engine.exact_search_string(field, value);
            }
            else {
                 cout << "invalied field\n";
                continue;
            }

            if (results.empty()) {
                 cout << "no record found \n";
            }
            else {
                 cout << "result:\n";
                for (const auto& r : results) {
                     cout << "  " << r << "\n";
                }
            }
            continue;
        }

        if (command == "range_search") {
             string field;
            uint64_t low, high;

            if (!(iss >> field >> low >> high)) {
                 cout << "invalied format\n";
                continue;
            }

             vector< string> results;

            if (field == "timestamp") {
                results = engine.range_search_timestamp(low, high);
            }
            else if (field == "resource_id") {
                results = engine.range_search_resource_id(static_cast<uint32_t>(low),
                    static_cast<uint32_t>(high));
            }
            else {
                 cout << "invalied format\n";
                continue;
            }

            if (results.empty()) {
                 cout << "no record was found.\n";
            }
            else {
                 cout << "result:\n";
                for (const auto& r : results) {
                     cout << "  " << r << "\n";
                }
            }
            continue;
        }

        if (command == "prefix_search") {
             string field, prefix;
            if (!(iss >> field >> prefix)) {
                 cout << "invalied format\n";
                continue;
            }

            if (field != "resource_name" && field != "event_type") {
                 cout << "invalied format\n";
                continue;
            }

            auto results = engine.prefix_search_string(field, prefix);

            if (results.empty()) {
                 cout << "no record was found\n";
            }
            else {
                 cout << "result:\n";
                for (const auto& r : results) {
                     cout << "  " << r << "\n";
                }
            }
            continue;
        }

       

        
    }

    return 0;
}