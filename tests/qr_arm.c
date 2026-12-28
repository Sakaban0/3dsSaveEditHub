#include "../source/qr_scan.h"
int main(void){return 0;}
int test_frame(const uint16_t *pixels,int w,int h,char *out){
    int result=qrScan(pixels,w,h);
    if(result==QR_URL)strcpy(out,scanner.url);
    qrRelease();
    return result;
}
