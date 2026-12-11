#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#ifdef _MSC_VER
#include <process.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    fs::path root = fs::temp_directory_path() / "tree_checksum_test";
    fs::path output = fs::temp_directory_path() / "tree_checksum_output";
    std::error_code error;
    fs::remove_all(root, error);
    fs::remove_all(output, error);
    fs::create_directories(root / "nested", error);

    std::ofstream(root / "empty.txt", std::ios::binary).close();
    std::ofstream(root / "a.txt", std::ios::binary) << "abc";
    std::ofstream(root / "nested" / "binary.bin", std::ios::binary).put('\0').put('\x01');

    std::string first;
    for (int threads : {1, 2, 4, 8}) {
        std::string threads_text = std::to_string(threads);
#ifdef _MSC_VER
        intptr_t status = _spawnl(_P_WAIT, argv[1], argv[1],
            "--root", root.string().c_str(),
            "--output-dir", output.string().c_str(),
            "--threads", threads_text.c_str(),
            "--block-size", "1",
            nullptr);
#else
        std::stringstream command;
        command << "\"" << argv[1] << "\" --root \"" << root.string()
                << "\" --output-dir \"" << output.string()
                << "\" --threads " << threads << " --block-size 1";
        int status = std::system(command.str().c_str());
#endif
        if (status != 0) {
            return 1;
        }
        std::ifstream manifest(output / "manifest.sha256");
        std::ostringstream text;
        text << manifest.rdbuf();
        if (threads == 1) {
            first = text.str();
        } else if (text.str() != first) {
            return 3;
        }
    }

    fs::remove_all(root, error);
    fs::remove_all(output, error);
    return 0;
}
