// SPDX-License-Identifier: GPL-3.0-or-later
// Test the picker without opening any serial devices.
#include "../../src/frontend/qt_sdl/NCardPorts.h"
#include <QApplication>
#include <QLineEdit>
#include <cstdio>

using namespace NCardLab;
static void expect(PortPicker& box,const QString& name) {
    if (box.portName()!=name) qFatal("Expected '%s', got '%s'",qPrintable(name),qPrintable(box.portName()));
}

int main(int argc,char **argv) {
    QApplication app(argc,argv);
    SerialPort bt{"COM3","Bluetooth",false}, a{"COM5","EeviCart Reader",true},
        b{"COM12","EeviCart Reader",true}, generic{"COM8","USB Serial Device",false};
    PortPicker picker("");
    picker.updatePorts({},true);
    expect(picker,"");
    picker.updatePorts({bt,generic});
    expect(picker,"");
    picker.updatePorts({bt,a,generic});
    expect(picker,"COM5");
    picker.updatePorts({bt,a,b,generic});
    expect(picker,"");
    picker.setCurrentIndex(2);
    picker.activated(2);
    picker.updatePorts({a,b});
    expect(picker,"COM12");
    picker.updatePorts({a});
    expect(picker,"COM5");
    picker.updatePorts({});
    expect(picker,"");
    picker.setEditText("COM42");
    picker.lineEdit()->textEdited("COM42");
    picker.updatePorts({bt,a});
    expect(picker,"COM42");
    picker.updatePorts({bt,a},true);
    expect(picker,"COM5");
    PortPicker last("COM12");
    last.updatePorts({a,b});
    expect(last,"COM12");
    last.updatePorts({a,bt});
    expect(last,"COM5");
    last.updatePorts({{"COM5","Bluetooth",false}});
    expect(last,"");
    auto ports=serialPorts();
    PortPicker live("");
    live.updatePorts(ports,true);
    for (int i=0;i<live.count();i++)
        std::printf("%s\n",qPrintable(live.itemText(i)));
    std::printf("Selected %s\n",qPrintable(live.portName()));
    if (argc==2) expect(live,QString::fromLocal8Bit(argv[1]));
    std::puts("PASS serial selection, hotplug, manual override, refresh and multiple readers");
}
