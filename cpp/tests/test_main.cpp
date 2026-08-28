#include "test_framework.hpp"

int main(int argc, char** argv) {
    std::string filter;
    if (argc > 1) {
        if (std::string(argv[1]) == "-t" && argc > 2) {
            filter = argv[2];
        } else {
            filter = argv[1];
        }
    }
    return test::run_all(filter);
}