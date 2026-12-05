#include "joystick/axisresponse.h"
#include <cstdlib>
#include <iostream>
using namespace joystick;
static void check(bool ok, const char *message) {
    if (!ok) { std::cerr << message << '\n'; std::exit(1); }
}
int main() {
    AxisResponse c;
    c.deadzone = 90;
    for (int x = -90; x <= 90; ++x) check(output(x,c)==0,"inclusive deadzone");
    check(output(91,c)>0 && output(-91,c)<0,"outside deadzone");
    check(output(rawMin,c)==-outputMax && output(rawMax,c)==outputMax,"endpoints");
    c.center=-32668;
    check(output(c.center,c)==0 && output(rawMax,c)==outputMax,"offset throttle");
    check(rawMax-c.center==65435,"wide signed delta");
    c.center=rawMin;
    check(output(rawMin,c)==0 && output(rawMax,c)==outputMax,"one-sided throttle");
    c.center=rawMax;
    check(output(rawMax,c)==0 && output(rawMin,c)==-outputMax,"reverse one-sided throttle");
    c.center=-10000;
    check(output(-10000,c)==0 && output(-10090,c)==0 && output(-9910,c)==0,"shifted deadzone");
    c.deadzone=65535;
    check(output(rawMin,c)==0 && output(rawMax,c)==0,"fully muted axis");
    c={0,0,30,80,60};
    check(output(rawMax,c)==26214 && output(rawMin,c)==-26214,"rate cap");
    check(response(16384,c)<0.4,"expo/center sensitivity");
    int prev=-outputMax;
    for (int x=rawMin;x<=rawMax;++x) {
        const int y=output(x,c);
        check(y>=prev && std::abs(y)<=outputMax,"monotonic bounded response");
        prev=y;
    }
    c={0,0,100,0,100};
    check(output(rawMax,c)==0,"max zero overrides center rate");
}
