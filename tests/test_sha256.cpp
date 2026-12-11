#include "checksum/Sha256.hpp"

#include <cassert>
#include <string>

int main() {
    Sha256 empty;
    assert(empty.final() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    Sha256 abc;
    abc.update("abc", 3);
    assert(abc.final() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    const std::string long_string(1000000, 'a');
    Sha256 one;
    one.update(long_string.data(), long_string.size());
    assert(one.final() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    Sha256 split;
    for (std::size_t i = 0; i < long_string.size(); i += 7) {
        split.update(long_string.data() + i, std::min<std::size_t>(7, long_string.size() - i));
    }
    assert(split.final() == "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");

    std::string abcde = "abcde";
    Sha256 block1;
    block1.update(abcde.data(), abcde.size());
    Sha256 block2;
    block2.update("a", 1);
    block2.update("bcde", 4);
    assert(block1.final() == block2.final());
    return 0;
}
