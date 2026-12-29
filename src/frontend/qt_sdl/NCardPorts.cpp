// SPDX-License-Identifier: GPL-3.0-or-later
#include "NCardPorts.h"
#include <QDir>
#include <QFile>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QRegularExpression>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#include <setupapi.h>
#endif

namespace NCardLab {
namespace {
bool isReader(const QString& text) {
    return text.contains("EeviCart",Qt::CaseInsensitive);
}

#ifdef Q_OS_WIN
// The standard USB serial driver may give every device a generic friendly
// name. Ask for the product name reported by the bus without opening the port.
void enumerate(PortList& ports) {
    static const GUID portsClass={0x4d36e978,0xe325,0x11ce,{0xbf,0xc1,0x08,0x00,0x2b,0xe1,0x03,0x18}};
    static const DEVPROPKEY busDescription={
        {0x540b947e,0x8b40,0x45bc,{0xa8,0xa2,0x6a,0x0b,0x89,0x4c,0xbd,0xa2}},4};
    HDEVINFO devices=SetupDiGetClassDevsW(&portsClass,nullptr,nullptr,DIGCF_PRESENT);
    if (devices==INVALID_HANDLE_VALUE) return;
    SP_DEVINFO_DATA dev{};
    dev.cbSize=sizeof dev;
    const QRegularExpression com("^COM[1-9][0-9]{0,4}$");
    for (DWORD i=0;SetupDiEnumDeviceInfo(devices,i,&dev);++i) {
        HKEY key=SetupDiOpenDevRegKey(devices,&dev,DICS_FLAG_GLOBAL,0,DIREG_DEV,KEY_QUERY_VALUE);
        if (key==INVALID_HANDLE_VALUE) continue;
        wchar_t port[32]={}, bus[256]={}, friendly[256]={};
        DWORD type=0, bytes=sizeof(port)-sizeof(wchar_t);
        LONG result=RegQueryValueExW(key,L"PortName",nullptr,&type,reinterpret_cast<BYTE*>(port),&bytes);
        RegCloseKey(key);
        if (result!=ERROR_SUCCESS || type!=REG_SZ) continue;
        auto name=QString::fromWCharArray(port).toUpper();
        if (!com.match(name).hasMatch()) continue;
        DEVPROPTYPE prop=0;
        if (!SetupDiGetDevicePropertyW(devices,&dev,&busDescription,&prop,reinterpret_cast<BYTE*>(bus),
                                      sizeof(bus)-sizeof(wchar_t),nullptr,0) || prop!=DEVPROP_TYPE_STRING)
            bus[0]=0;
        if (!SetupDiGetDeviceRegistryPropertyW(devices,&dev,SPDRP_FRIENDLYNAME,&type,
                reinterpret_cast<BYTE*>(friendly),sizeof(friendly)-sizeof(wchar_t),nullptr) || type!=REG_SZ)
            friendly[0]=0;
        QString label=QString::fromWCharArray(friendly).remove(" ("+name+")");
        QString product=QString::fromWCharArray(bus);
        if (isReader(product) || (!isReader(label) && !product.isEmpty())) label=product;
        ports.append(SerialPort{name,label,isReader(label)});
    }
    SetupDiDestroyDeviceInfoList(devices);
}
#else
void enumerate(PortList& ports) {
#ifdef Q_OS_MACOS
    const QStringList patterns={"cu.*"};
#else
    const QStringList patterns={"ttyACM*","ttyUSB*","ttyS*","rfcomm*"};
#endif
    QDir dev("/dev");
    for (const auto& file:dev.entryList(patterns,QDir::System|QDir::Files)) {
        QString label;
#ifdef Q_OS_LINUX
        QDir parent(QFileInfo("/sys/class/tty/"+file+"/device").canonicalFilePath());
        for (int i=0;i<5 && parent.absolutePath().startsWith("/sys/");++i) {
            QFile product(parent.filePath("product"));
            if (product.open(QFile::ReadOnly)) {
                label=QString::fromUtf8(product.readLine(256)).trimmed();
                break;
            }
            if (!parent.cdUp()) break;
        }
#endif
        ports.append(SerialPort{dev.filePath(file),label,isReader(label)||isReader(file)});
    }
}
#endif
}

PortList serialPorts() {
    PortList ports;
    enumerate(ports);
    std::sort(ports.begin(),ports.end(),[](const SerialPort& a,const SerialPort& b) {
        if (a.reader!=b.reader) return a.reader;
        if (a.name.size()!=b.name.size()) return a.name.size()<b.name.size();
        return a.name<b.name;
    });
    return ports;
}

PortPicker::PortPicker(const QString& previous):remembered(previous) {
    setEditable(true);
    setInsertPolicy(QComboBox::NoInsert);
    setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
    setMinimumContentsLength(20);
    setAccessibleName("Serial port");
    setCompleter(nullptr);
    connect(lineEdit(),&QLineEdit::textEdited,this,[this](const QString& text){manual=!text.isEmpty();});
    connect(this,qOverload<int>(&QComboBox::activated),this,[this](int){manual=true;});
}

QString PortPicker::portName() const {
    int i=findText(currentText(),Qt::MatchFixedString);
    auto value=i<0 ? currentText().trimmed() : itemData(i).toString();
#ifdef Q_OS_WIN
    value=value.toUpper();
#endif
    return value;
}

void PortPicker::updatePorts(const PortList& ports,bool rescan) {
    if (!rescan && entries==ports) return;
    const QString old=portName();
    const bool typed=manual && findData(old)<0;
    if (rescan) manual=false;
    QSignalBlocker blocked(this);
    clear();
    entries=ports;
    int readers=0, choice=-1;
    for (const auto& p:ports) {
        addItem(p.description.isEmpty()?p.name:p.name+"  —  "+p.description,p.name);
        if (p.reader) {
            ++readers;
            if (readers==1 || p.name==remembered) choice=count()-1;
        }
    }
    if (manual && (typed || findData(old)>=0)) {
        setCurrentIndex(findData(old));
        if (currentIndex()<0) setEditText(old);
    } else {
        manual=false;
        if (readers>1 && itemData(choice).toString()!=remembered) choice=-1;

        setCurrentIndex(choice);
    }
    lineEdit()->setPlaceholderText(readers>1 ? "Select an EeviCart reader" :
        ports.isEmpty() ? "No ports found. Enter a port" : "Select or enter a port");
}
}
