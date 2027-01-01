#include "module_test.h"

#define DEV "/sys/bus/usb/devices/"

int main(void) {
    char *root = fixture_root();
    fixture_write(root, DEV "usb1/idVendor", "1d6b\n");
    fixture_write(root, DEV "1-0:1.0/bInterfaceClass", "09\n");
    fixture_link(root, DEV "1-0:1.0/driver", "../../../bus/usb/drivers/hub");
    fixture_write(root, DEV "1-1/idVendor", "0781\n");
    fixture_write(root, DEV "1-1/idProduct", "5567\n");
    fixture_write(root, DEV "1-1/product", "Cruzer Blade\n");
    fixture_write(root, DEV "1-1/speed", "480\n");
    fixture_write(root, DEV "1-1:1.0/bInterfaceClass", "08\n");
    fixture_link(root, DEV "1-1:1.0/driver", "../../../bus/usb/drivers/usb-storage");
    fixture_write(root, DEV "1-1:1.1/bInterfaceClass", "ff\n");
    /* similar names must not be mixed up */
    fixture_write(root, DEV "1-1.1/idVendor", "046d\n");
    fixture_write(root, DEV "1-1.1:1.0/bInterfaceClass", "03\n");

    epa_fact_set_t facts;
    run_module("usb", root, &facts);
    CHECK(get(&facts, "device_count")->num == 3);

    const epa_fact_set_t *d = item(&facts, "devices", 0);
    CHECK_STR(get(d, "port")->str, "1-1");
    CHECK_STR(get(d, "product")->str, "Cruzer Blade");
    CHECK_STR(get(d, "serial")->str, "not provided by the device");
    CHECK_STR(get(d, "speed_mbps")->str, "480");
    CHECK(count(d, "interfaces") == 2);
    CHECK_STR(get(item(d, "interfaces", 0), "class")->str, "Mass storage");
    CHECK_STR(get(item(d, "interfaces", 0), "driver")->str, "usb-storage");
    CHECK_STR(get(item(d, "interfaces", 1), "driver")->str, "no driver bound");

    CHECK(count(item(&facts, "devices", 1), "interfaces") == 1);
    d = item(&facts, "devices", 2);
    CHECK_STR(get(d, "port")->str, "usb1");
    CHECK_STR(get(item(d, "interfaces", 0), "driver")->str, "hub");
    epa_facts_free(&facts);
    fixture_remove(root);

    run_module("usb", "/nonexistent", &facts);
    CHECK_STR(get(&facts, "devices")->str, "no USB support");
    epa_facts_free(&facts);
    return TEST_RESULT();
}
