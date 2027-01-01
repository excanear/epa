#include "epa/sha256.h"
#include "test.h"

static void expect(const char *data, size_t size, const char *want) {
    char hex[EPA_SHA256_HEX_SIZE];
    epa_sha256_hex(data, size, hex);
    CHECK_STR(hex, want);
}

int main(void) {
    /* FIPS 180-4 / NIST examples */
    expect("", 0, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    expect("abc", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    const char *two = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"; /* 56 bytes */
    expect(two, 56, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    char *million = malloc(1000000);
    memset(million, 'a', 1000000);
    expect(million, 1000000, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    free(million);
    return TEST_RESULT();
}
