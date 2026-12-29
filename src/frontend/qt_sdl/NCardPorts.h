// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QComboBox>
#include <QVector>

namespace NCardLab {
struct SerialPort {
    QString name;
    QString description;
    bool reader;
    bool operator==(const SerialPort& other) const {
        return name==other.name && description==other.description && reader==other.reader;
    }
};
using PortList=QVector<SerialPort>;
PortList serialPorts();

class PortPicker final : public QComboBox {
    PortList entries;
    QString remembered;
    bool manual=false;
public:
    explicit PortPicker(const QString& previous);
    void updatePorts(const PortList& ports, bool rescan=false);
    QString portName() const;
};
}
