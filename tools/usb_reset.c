/* macOS: when the watch is plugged in but silent on USB (after a crash or a test sleep the Mac keeps a dead link),
   this makes the Mac connect to it again, as if the cable was pulled.
   clang -o /tmp/usb_reset tools/usb_reset.c -framework IOKit -framework CoreFoundation && /tmp/usb_reset */
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>
#include <stdio.h>
int main(void)
{
    CFMutableDictionaryRef m = IOServiceMatching("IOUSBHostDevice");
    int v = 0x303a, p = 0x1001;
    CFDictionarySetValue(m, CFSTR("idVendor"), CFNumberCreate(NULL, kCFNumberIntType, &v));
    CFDictionarySetValue(m, CFSTR("idProduct"), CFNumberCreate(NULL, kCFNumberIntType, &p));
    io_service_t s = IOServiceGetMatchingService(0, m);
    if (!s) { puts("no device"); return 1; }
    IOCFPlugInInterface **pl; SInt32 score; IOUSBDeviceInterface650 **d;
    IOReturn r = IOCreatePlugInInterfaceForService(s, kIOUSBDeviceUserClientTypeID, kIOCFPlugInInterfaceID, &pl, &score);
    if (r) { printf("plugin %x\n", r); return 1; }
    (*pl)->QueryInterface(pl, CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID650), (LPVOID *)&d);
    printf("open %x\n", (*d)->USBDeviceOpenSeize(d));
    printf("reenumerate %x\n", (*d)->USBDeviceReEnumerate(d, 0));
    (*d)->USBDeviceClose(d);
}
