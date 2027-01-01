// SPDX-License-Identifier: GPL-3.0-or-later
#include "NCardLab.h"
#include "format/runtime.h"
#include "EmuInstance.h"
#include "Platform.h"
#include "NCardPorts.h"
#include <QtWidgets>
#include <QProcess>
#include <QTemporaryDir>
#include <QLockFile>
#include <functional>

namespace NCardLab {
namespace {
using Action=std::function<void()>;

// Pass only input settings to the isolated lab profile. The child can use
// the parent's unsaved controls without opening its TOML file for writing.
QStringList inputPaths() {
    QStringList paths{"JoystickID"};
    for (const QString &prefix : {QString("Keyboard."),QString("Joystick.")}) {
        for (const char *button:EmuInstance::buttonNames) paths << prefix+button;
        for (const char *hotkey:EmuInstance::hotkeyNames) paths << prefix+hotkey;
    }
    return paths;
}

QString controls(int instance) {
    auto table=Config::GetLocalTable(instance);
    QStringList values;
    for (const auto &key:inputPaths()) values << QString::number(table.GetInt(key.toStdString()));
    return values.join(',');
}

class Workbench final : public QDialog {
    QTabWidget *tabs=new QTabWidget;
    QLineEdit *folder=new QLineEdit;
    PortPicker *port;
    QWidget *portBar=new QWidget;
    QComboBox *branch=new QComboBox;
    QComboBox *size=new QComboBox;
    QComboBox *cluster=new QComboBox;
    QComboBox *launch=new QComboBox;
    QComboBox *model=new QComboBox;
    QComboBox *fault=new QComboBox;
    QSpinBox *row=new QSpinBox,*bits=new QSpinBox,*seed=new QSpinBox;
    QPlainTextEdit *log=new QPlainTextEdit;
    QLabel *state=new QLabel;
    QProgressBar *busy=new QProgressBar;
    QWidget *settings=new QWidget;
    QSettings prefs{"NCardLab","melonDS"};
    const int instance;
    bool working=false;
#ifdef NCARD_EXPLORER
    QPushButton *eject=new QPushButton("Eject drive");
    QPushButton *explore=new QPushButton("Open drive");
    QComboBox *letters=new QComboBox;
    QCheckBox *allowWrite=new QCheckBox("Read and write");
    QString mounted;
    QProcess *driveProcess=nullptr;
#endif
    QStringList games;
    QString stock,cheats;
    QString root() const { return QDir(folder->text().trimmed()).absolutePath(); }
    QString path(QString file) const { return QDir(root()).filePath(file); }
    QString journal() const { return branch->currentText(); }
    QString chip() const {
        QFile f(path("id.txt"));
        if (!f.open(QFile::ReadOnly)) return {};
        return QString::fromLatin1(f.readLine(32)).trimmed();
    }
    void message(const QString& text) { log->appendPlainText(text); }
    void reject() override { if (!working) QDialog::reject(); }
    void closeEvent(QCloseEvent* e) override {
        if (working) e->ignore(); else QDialog::closeEvent(e);
    }
    QPushButton* button(const QString& title, Action action) {
        auto b=new QPushButton(title);
        b->setAutoDefault(false);
        connect(b,&QPushButton::clicked,this,[action]{action();});
        return b;
    }
    static QLabel* note(QString text) {
        auto l=new QLabel(text);
        l->setTextFormat(Qt::PlainText);
        l->setWordWrap(true);
        return l;
    }
    QFormLayout* tab(const QString& title,const QString& description) {
        auto page=new QWidget;
        auto f=new QFormLayout(page);
        f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
        f->setVerticalSpacing(12);
        f->addRow(note(description));
        tabs->addTab(page,title);
        return f;
    }
    void refresh() {
        QString last=journal();
        branch->clear();
        branch->addItem("changes.ncs");
        QDir dir(root());
        branch->addItems(dir.entryList({"*.ncs.fork-*","*.ncs"},QDir::Files).filter(
            QRegularExpression("^(?!changes[.]ncs$).+")));
        if (branch->findText(last)>=0) branch->setCurrentText(last);
        auto id=chip();
        bool ready=!id.isEmpty() && QFileInfo(path("nand.bin")).isFile() &&
                   QFileInfo(path("changes.ncs")).isFile();
        state->setText(ready ? QString("Virtual cart   ·   %1 MiB   ·   %2")
            .arg(QFileInfo(path("nand.bin")).size()/2112/512).arg(id)
            : "No virtual cart in this folder. Create one or connect a reader.");
        prefs.setValue("workspace",root());
    }
    void job(std::function<bool()> action) {
        if (working || folder->text().trimmed().isEmpty()) return;
        if (!QDir().mkpath(root())) {message("Cannot create the workspace.");return;}
        QLockFile lock(path(".ncard.lock"));
        lock.setStaleLockTime(0);
        if (!lock.tryLock()) {message("Workspace busy or read-only. Close other sessions first.");return;}
        working=true;
        portBar->setEnabled(false);
        busy->show();
        tabs->setDisabled(true);settings->setDisabled(true);
        bool ok=action();
        tabs->setEnabled(true);settings->setEnabled(true);
        busy->hide();working=false;
        portBar->setEnabled(true);
        message(ok?"Done.":"Stopped. Review the log above.");
        refresh();
    }
    bool run(QStringList args,QProcessEnvironment env={},bool game=false) {
        QProcess process;
        process.setWorkingDirectory(root());
        auto clean=QProcessEnvironment::systemEnvironment();
        for (auto key:clean.keys())
            if (key.startsWith("NC_") || key.startsWith("MELONDS_NCARD") || key.startsWith("MELONDS_LAB_"))
                clean.remove(key);
        clean.insert(env);
        if (game) clean.insert("MELONDS_LAB_INPUT", controls(instance));
        process.setProcessEnvironment(clean);
        process.setProcessChannelMode(QProcess::MergedChannels);
        QEventLoop wait;
        connect(&process,qOverload<int,QProcess::ExitStatus>(&QProcess::finished),&wait,&QEventLoop::quit);
        connect(&process,&QProcess::errorOccurred,&wait,[&](QProcess::ProcessError code){
            if (code==QProcess::FailedToStart) wait.quit();
        });
        const bool importing=args.value(0)=="capture" || args.value(0)=="import";
        QByteArray pending;
        auto drain=[&] {
            auto data=process.readAllStandardOutput();
            if (importing) {
                pending+=data;
                int end;
                while ((end=pending.indexOf('\n'))>=0) {
                    const auto line=pending.left(end).trimmed();
                    pending.remove(0,end+1);
                    int pages,total;
                    if (line.startsWith("Read ") &&
                        std::sscanf(line.constData(),"Read %d of %d",&pages,&total)==2 &&
                        pages>=0 && pages<=total && total>0) {
                        busy->setRange(0,total);
                        busy->setValue(pages);
                    } else if (line.startsWith("Verifying ")) busy->setRange(0,0);
                    message(QString::fromLocal8Bit(line));
                }
                return;
            }
            if (!data.isEmpty()) message(QString::fromLocal8Bit(data).trimmed());
        };
        connect(&process,&QProcess::readyReadStandardOutput,&wait,drain);
#ifdef NCARD_EXPLORER
        QTimer watch;
        if (!game && args.value(0)=="drive") {
            driveProcess=&process;
            mounted=args.at(1)+":/";
            explore->setEnabled(false);
            explore->show();
            eject->show();
            eject->setEnabled(true);
            connect(&watch,&QTimer::timeout,&wait,[&] {
                if (!explore->isEnabled() && QDir(mounted).exists()) {
                    watch.stop();
                    explore->setEnabled(true);
                    message("Mounted "+mounted+"  •  Close files and select Eject drive before disconnecting.");
                }
            });
            watch.start(400);
        }
#endif
        if (!game) args.prepend("--ncard-tool");
        process.start(QCoreApplication::applicationFilePath(),args);
        if (process.state()!=QProcess::NotRunning) wait.exec();
        drain();
        if (!pending.isEmpty()) message(QString::fromLocal8Bit(pending));
        busy->setRange(0,0);
#ifdef NCARD_EXPLORER
        if (driveProcess==&process) {
            watch.stop();
            driveProcess=nullptr;
            explore->hide();
            eject->hide();
            mounted.clear();
        }
#endif
        if (process.error()==QProcess::FailedToStart || process.exitStatus()!=QProcess::NormalExit) {
            message(process.errorString());return false;
        }
#ifdef NCARD_EXPLORER
        if (process.exitCode()==44 && args.value(1)=="drive" && args.value(3)=="rw") {
            args.removeFirst();
            args[2]="ro";
            return run(args);
        }
#endif
        if (env.contains("MELONDS_NCARD_USB_TEST")) {
            // Only a verified eject returns 43. Closing the window does not count.
            if (process.exitCode()==43) return true;
            message("USB test stopped before verification.");return false;
        }
        if (process.exitCode()) {
            message(QString("Operation returned %1.").arg(process.exitCode()));return false;
        }
        return true;
    }
    QString guest(QTemporaryDir& tmp,QString name) {
        QString src=":/ncard/"+name;
        if (!QFile::exists(src)) {
            src=path(name);
            if (!QFileInfo(src).isFile()) src=QDir(QCoreApplication::applicationDirPath()).filePath(name);
        }
        QString dest=tmp.filePath(name);
        if (!tmp.isValid() || !QFile::copy(src,dest)) {
            message("Missing "+name+". Select a folder containing the launcher or use a bundled build.");
            return {};
        }
        QFile::setPermissions(dest,QFileDevice::ReadOwner|QFileDevice::WriteOwner);
        return QDir(root()).relativeFilePath(dest);
    }
    bool create() {
        for (QString f:{"nand.bin","id.txt","changes.ncs","fat.bin","ready.txt","readback.nds"})
            if (QFile::exists(path(f))) { message("Choose a new folder. Existing cart files are protected.");return false; }
        QTemporaryDir tmp(path(".creating-XXXXXX"));
        QString menu=guest(tmp,"xmenu.dat"), disk=guest(tmp,"XuluDisk.nds");
        if (menu.isEmpty() || disk.isEmpty()) return false;
        QString prefix=QFileInfo(menu).path()+"/";
        int index=size->currentIndex();
        QString mb=QString::number(size->currentData().toInt());
        QString id=QStringList{"0x2514f1ec","0x2514daec","0x2514dcec","0x2514d3ec","0x2555d5ec"}[index];
        QStorageInfo storage(root());
        if (storage.isValid() && storage.bytesAvailable()<(qint64(mb.toInt())*2200+32768)*1024) {
            message("Insufficient space to build this image.");return false;
        }
        const auto kib=cluster->currentData().toString();
        QStringList args={"image",mb,"128",kib,"fat",prefix+"fat.bin",menu};
        QProcessEnvironment env;
        if (!stock.isEmpty()) env.insert("NC_BANKS",stock);
        if (!cheats.isEmpty()) env.insert("NC_CHEATS",cheats);
        QMap<QString,QString> aliases;
        QSet<QString> taken;
        for (const QString& game:games) {
            QFileInfo info(game);
            auto base=info.absolutePath()+"/"+info.completeBaseName();
            if (!aliases.contains(base)) {
                QString stem=info.completeBaseName().toUpper().remove(QRegularExpression("[^A-Z0-9_-]")).left(8);
                if (stem.isEmpty()) stem="GAME";
                QString unique=stem;
                for (int suffix=2;taken.contains(unique);++suffix) {
                    auto tail=QString::number(suffix);
                    unique=stem.left(8-tail.size())+tail;
                }
                taken.insert(unique);
                aliases[base]=unique;
            }
            const auto alias=aliases[base]+"."+info.suffix().toUpper();
            if (info.suffix().size()>3 || info.suffix().isEmpty()) {
                message("A file extension must contain one to three characters.");return false;
            }
            env.insert(QString("NC_ALIAS_%1").arg(args.size()-6),alias);
            message(info.fileName()+" → "+alias);
            args<<game;
        }
        message("Building a "+mb+" MiB cartridge…");
        if (!run(args,env) || !run({"image",mb,"128",kib,prefix+"fat.bin",prefix+"nand.bin"})) return false;
        message("Installing and verifying XuluDisk…");
        if (!run({"install",prefix+"nand.bin",id,prefix+"changes.ncs",disk,prefix+"readback.nds"})) return false;
        QFile info(tmp.filePath("id.txt"));
        if (!info.open(QFile::WriteOnly) || info.write(id.toLatin1())!=id.size() || !info.flush()) return false;
        info.close();
        for (QString name:{"nand.bin","changes.ncs","id.txt"})
            if (!QFile::rename(tmp.filePath(name),path(name))) {message("Cannot publish "+name);return false;}
        message("Virtual cart verified. The temporary FAT image has been removed.");
        return true;
    }
    bool cart() {
        if (!chip().isEmpty() && QFileInfo(path("nand.bin")).isFile() &&
            !journal().isEmpty() && QFileInfo(path(journal())).isFile()) return true;
        message("Select a virtual cart folder containing nand.bin, id.txt and a journal.");return false;
    }
    bool connectPort() {
        auto p=port->portName().trimmed();
        if (p.isEmpty()) {message("Select or enter the EeviCart port first.");return false;}
        prefs.setValue("port",p);return true;
    }
    bool play(QString source,QString name,QString title,bool physical=false) {
        const bool reader=!source.isEmpty();
        if (reader ? !connectPort() : !cart()) return false;
        QTemporaryDir tmp(path(".launch-XXXXXX"));
        QString rom=guest(tmp,name);
        if (rom.isEmpty()) return false;
        if (!rom.endsWith(".nds",Qt::CaseInsensitive)) {
            auto target=QFileInfo(rom).path()+"/launcher.nds";
            if (!QFile::rename(path(rom),path(target))) return false;
            rom=target;
        }
        QProcessEnvironment env;
        env.insert("MELONDS_NCARD",reader ? source+port->portName() : "nand.bin");
        env.insert("MELONDS_LAB_SESSION",title);
        if (physical) env.insert("MELONDS_LAB_WRITE","1");
        if (!reader) {
            env.insert("MELONDS_NCARD_STATE",journal());
            env.insert("MELONDS_NCARD_ID",chip());
            env.insert("MELONDS_NCARD_MODEL",model->currentData().toString());
        }
        if (name=="XuluDisk.nds" && title.startsWith("USB ")) {
            env.remove("MELONDS_NCARD_STATE");
            env.insert("MELONDS_NCARD_USB_TEST","1");
            env.insert("MELONDS_NCARD_USB",title.right(3).toLower());
        }
        if (name=="BootLab.nds") env.insert("MELONDS_NCARD_BOOT","1");
        if (name=="nrioTool.nds" || name=="xulumenu.dsi") {
            // Use private system-file copies. The lab must never open the
            // user's firmware or console NAND for writing.
            auto cfg=Config::GetGlobalTable();
            if (cfg.GetBool("DSi.ExternalBIOSEnable")) {
                const QDir sys(tmp.path());
                for (const char *key : {"BIOS7Path","BIOS9Path","FirmwarePath"}) {
                    auto name=cfg.GetString(std::string("DSi.")+key);
                    auto from=QString::fromStdString(melonDS::Platform::GetLocalFilePath(name));
                    QString to=sys.filePath(key);
                    if (name.empty() || !QFile::copy(from,to) ||
                        !QFile::setPermissions(to,QFileDevice::ReadOwner|QFileDevice::WriteOwner)) {
                        message(QString("Check the DSi %1 setting. Could not copy the file.").arg(key));
                        return false;
                    }
                }
                env.insert("MELONDS_LAB_DSI_SYSTEM",sys.absolutePath());
                message("Using temporary copies of configured DSi BIOS and firmware.");
            } else message("Using built-in DSi BIOS. Some games need external DSi system files.");
            QString sd=reader?"EeviCart-Lab/dsi-dumps.img":"ncard-sd.img";
            if (reader && !QDir(root()).mkpath("EeviCart-Lab")) return false;
            QFile index(path(sd+".idx"));
            if (QFile::exists(path(sd)) || index.exists()) {
                if (!QFileInfo(path(sd)).isFile() || !index.open(QFile::ReadOnly) ||
                    index.readLine(80).trimmed()!="SIZE 3221225472") {
                    message("Unexpected virtual SD or index. Preserve both files and check the workspace.");
                    return false;
                }
            }
            env.insert("MELONDS_LAB_SD_PATH",sd);
            env.insert("MELONDS_NCARD_DSI","1");
            env.insert("MELONDS_NCARD_LAB_SD","1");
            if (name=="nrioTool.nds") env.insert("MELONDS_LAB_TOOL",path(rom));
        }
        message("Starting "+title+". Close the emulation window to return here.");
        return run({path(rom)},env,true);
    }
    void importCart(bool reader) {
        QStringList args;
        if (reader) {
            if (!connectPort()) return;
            args=QStringList{"capture",port->portName()};
        } else {
            auto file=QFileDialog::getOpenFileName(this,"Select a full interleaved or main NAND capture",root());
            if (file.isEmpty()) return;
            bool ok=false;
            auto id=QInputDialog::getText(this,"Cartridge geometry","NAND ID from Check Cart (8 hex digits)",QLineEdit::Normal,{},&ok).trimmed();
            if (!ok) return;
            if (!QRegularExpression("^[0-9A-Fa-f]{8}$").match(id).hasMatch()) {
                message("Enter eight hexadecimal digits.");return;
            }
            args=QStringList{"import",id,file};
        }
        bool ok=false;
        auto dest=QInputDialog::getText(this,"New cartridge",reader ?
            "Read the full NAND and spare data into a new subfolder. Keep the reader connected. SRAM is separate." :
            "New subfolder in the workspace",QLineEdit::Normal,"Imported",&ok).trimmed();
        if (!ok) return;
        if (!QRegularExpression("^[a-zA-Z0-9_ -]{1,64}$").match(dest).hasMatch() || QFileInfo::exists(path(dest))) {
            message("Choose a new folder name using letters, digits, spaces, - or _.");return;
        }
        args<<dest;
        if (!reader) {
            const qint64 bytes=QFileInfo(args[2]).size();
            if (bytes>0 && !(bytes & (bytes-1))) {
                const auto needed=bytes/2048*64;
                auto extra=QFileDialog::getOpenFileName(this,QString("Full spare file (%1 MiB), not block 0").arg(needed>>20),root());
                if (extra.isEmpty()) return;
                if (QFileInfo(extra).size()!=needed) {
                    message(QString("This image needs %1 MiB of spare data. A block-0 backup only covers one block. "
                                    "Use Virtual cart → Import from EeviCart with the original cart inserted.").arg(needed>>20));
                    return;
                }
                args<<extra;
            }
        }
        job([&] {
            if (!run(args)) return false;
            folder->setText(path(dest));
            launch->setCurrentIndex(3);
            tabs->setCurrentIndex(0);
            return true;
        });
    }
    void virtualPage() {
        auto f=tab("Virtual cart","Use an existing cartridge folder, or choose a new folder to create one. Sessions write to the selected journal. The NAND base stays unchanged.");
        launch->addItem("XuluDisk  ·  Cold boot","BootLab.nds");
        launch->addItem("XuluMenu  ·  DS","xmenu.dat");
        launch->addItem("XuluMenu  ·  DSi","xulumenu.dsi");
        launch->addItem("nrioTool  ·  DSi","nrioTool.nds");
        launch->addItem("XuluDisk  ·  Direct","XuluDisk.nds");
        f->addRow("Launcher",launch);
        f->addRow("Journal",branch);
        model->addItem("Automatic (NAND ID)","auto");
        model->addItem("Generic (strict maps)","generic");
        model->addItem("DS-Linker (measured)","linker");
        model->addItem("Sunny Flash (estimated)","sunny");
        model->setToolTip("Virtual sessions only. Keeps the NAND ID, size and erase geometry.");
        f->addRow("Controller model",model);
        auto start=button("Start emulation",[this]{
            job([this]{return play({},launch->currentData().toString(),launch->currentText());});
        });
        start->setMinimumHeight(34);
        f->addRow("",start);
        f->addRow(new QLabel("<b>New cartridge</b>"));
        for (int value:{128,256,512,1024,2048}) size->addItem(QString::number(value)+" MiB",value);
        portRow(f);
        f->addRow("",button("Import from EeviCart (read only)…",[this]{importCart(true);}));
        size->setCurrentIndex(1);
        auto layout=new QHBoxLayout;
        layout->addWidget(size);
        layout->addWidget(new QLabel("Clusters"));
        layout->addWidget(cluster);
        auto updateClusters=[this] {
            int prior=cluster->currentData().toInt();
            cluster->clear();
            for (int value:{64,32,16}) {
                unsigned bits=udisk_format_type(size->currentData().toUInt()*2048,value);
                if (!bits) continue;
                auto title=QString("FAT%1  %2 KiB").arg(bits).arg(value);
                if (value==64) title+=" (recommended)";
                if (bits==32) title+=" (experimental)";
                cluster->addItem(title,value);
            }
            cluster->setCurrentIndex(qMax(0,cluster->findData(prior)));
        };
        connect(size,qOverload<int>(&QComboBox::currentIndexChanged),this,updateClusters);
        updateClusters();
        f->addRow("Capacity",layout);
        auto inputs=new QHBoxLayout;
        inputs->addWidget(button("Games…",[this]{
            auto paths=QFileDialog::getOpenFileNames(this,"Add games and homebrew",root(),"DS files (*.nds *.4mb *.4MB);;All files (*)");
            if (!paths.isEmpty()) {games=paths;message(QString("%1 files selected. Long names will get short aliases on the cart.").arg(games.size()));}
        }));
        inputs->addWidget(button("Stock backup…",[this]{
            auto file=QFileDialog::getOpenFileName(this,"Select XMENU.BAK",root());
            if (!file.isEmpty()) {stock=file;message("Stock backup: "+file);}
        }));
        inputs->addWidget(button("Cheats…",[this]{
            auto file=QFileDialog::getOpenFileName(this,"Select usrcheat.dat",root());
            if (!file.isEmpty()) {cheats=file;message("Cheats: "+file);}
        }));
        inputs->addWidget(button("Clear",[this]{games.clear();stock.clear();cheats.clear();message("Optional files cleared.");}));
        f->addRow("Optional files",inputs);
        f->addRow("",button("Create cart and install XuluDisk",[this]{job([this]{return create();});}));
        f->addRow(note("Uses your melonDS input settings. With no mappings, use the arrow keys, A B X Y L R, T for Start and S for Select."));
    }
#ifdef NCARD_EXPLORER
    void mountDrive(bool physical) {
        if (physical ? !connectPort() : !cart()) return;
        QString letter=letters->currentText();
        if (letter.isEmpty() || QDir(letter+":/").exists()) {
            message("Choose an unused drive letter.");
            return;
        }
        bool write=allowWrite->isChecked();
        QProcessEnvironment env;
        QStringList args={"drive",letter,write?"rw":"ro"};
        if (physical) {
            if (!QRegularExpression("^COM[1-9][0-9]{0,4}$",QRegularExpression::CaseInsensitiveOption)
                    .match(port->portName()).hasMatch()) {
                message("Enter the COM port of your EeviCart reader.");return;
            }
            if (write) {
#ifdef NCARD_EEVI_SERVICE
                if (QMessageBox::warning(this,"Allow physical N-Card writes?",
                    "Windows and other apps can change or delete files on the cartridge in "+
                    port->portName()+". Back up first. Never accept a Windows format or repair prompt. "
                    "Close files and eject here before unplugging. Continue?",
                    QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
                env.insert("MELONDS_LAB_DRIVE_WRITE",port->portName());
#else
                message("Physical writes require a service build.");return;
#endif
            }
            args<<"reader"<<port->portName();
        } else args<<"virtual"<<chip()<<journal();
        allowWrite->setChecked(false);
        message("Mounting drive "+letter+". Keep the reader connected until ejection finishes.");
        job([&]{return run(args,env);});
    }
    void drivePage() {
        auto f=tab("Mount drive","Open an EeviCart or the selected virtual cart in Windows Explorer. "
            "Close the EeviCart app first. Requires WinFsp 2.1 for Windows x64.");
        auto row=new QHBoxLayout;
        for (QChar letter:QString("NOPQRSTUVWXYZDEFGHIJKLM"))
            letters->addItem(QString(letter));
        for (int i=0;i<letters->count();++i)
            if (!QDir(letters->itemText(i)+":/").exists()) {letters->setCurrentIndex(i);break;}
        row->addWidget(letters); row->addWidget(allowWrite);
        f->addRow("Drive letter",row);
        portRow(f);
        f->addRow("EeviCart",button("Mount physical N-Card…",[this]{mountDrive(true);}));
        f->addRow("",note("N-Card writes are experimental. A FAT conflict opens the drive read-only. "
            "Keep enough space in the workspace for block backups."));
        f->addRow("Virtual cart",button("Mount selected journal",[this]{mountDrive(false);}));
        f->addRow("",note("Choose the cart folder and journal under Virtual cart. Changes go to that journal. "
            "Never format the drive. Wait for Done before removing a reader."));
    }
#endif
    void portRow(QFormLayout *form) {
        auto row=new QHBoxLayout;
        auto label=new QLabel("Serial &port");
        label->setBuddy(port);
        form->addRow(label,row);
        if (!portBar->parentWidget()) row->addWidget(portBar);
        connect(tabs,&QTabWidget::currentChanged,form,[this,row](int) {
            if (tabs->currentWidget()!=row->parentWidget()) return;
            if (!row->count()) row->addWidget(portBar);
            portBar->show();
            port->updatePorts(serialPorts());
        });
    }
    void readerPage() {
        auto f=tab("EeviCart","Insert the cartridge and close the reader’s desktop app. The standard session reads physical NAND and uses empty simulated SRAM. Changes disappear on exit.");
        auto bar=new QHBoxLayout;
        portRow(f);
        auto probe=[this](bool map) {
            job([this,map] {
                if (!connectPort()) return false;
                QStringList args={"probe",port->portName()};
                if (map) args<<"--check-map";
                return run(args);
            });
        };
        bar->addWidget(button("Check reader",[probe]{probe(false);}));
        bar->addWidget(button("Check B7 map",[probe]{probe(true);}));
        f->addRow("Reader checks",bar);
        f->addRow("",button("Open nrioTool · Read only",[this]{
            job([this]{return play("eevicart:","nrioTool.nds","EeviCart read only · Simulated SRAM");});
        }));
#ifdef NCARD_EEVI_SERVICE
        f->addRow(new QLabel("<b>N-Card service tools</b>"));
        f->addRow(note("ECR01 writes require 0.7.x. Snapshot mode checks and backs up the cartridge SRAM. Keep the reader connected throughout the session."));
        f->addRow("",button("Open nrioTool · SRAM snapshot",[this]{
            job([this]{return play("eevisave:","nrioTool.nds","EeviCart read only · SRAM snapshot");});
        }));
        auto battery=new QHBoxLayout;
        battery->addWidget(button("Save baseline",[this]{
            job([this]{return connectPort() && run({"battery",port->portName()});});
        }));
        battery->addWidget(button("Compare baseline…",[this]{
            auto dir=QFileDialog::getExistingDirectory(this,"Select a baseline with RAM0.BIN and RAM1.BIN",root());
            if (!dir.isEmpty()) job([&]{return connectPort() && run({"battery",port->portName(),dir});});
        }));
        f->addRow("Battery",battery);
        f->addRow("",button("Physical writes…",[this]{
            if (!connectPort()) return;
            if (QMessageBox::warning(this,"Enable physical cartridge writes?",
                "nrioTool will be able to change NAND and SRAM on "+port->portName()+
                ". Use a backed-up N-Card. Disconnecting during a write can damage the cart. Continue?",
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes)
                job([this]{return play("eeviwrite:","nrioTool.nds","PHYSICAL WRITES ON · NAND + SRAM",true);});
        }));
#endif
    }
    void filesPage() {
        auto f=tab("Files and saves","Choose a workspace containing a virtual cartridge or the EeviCart-Lab folder from an earlier kit. Exports never replace existing files.");
#ifdef _WIN32
        auto sd=new QHBoxLayout;
        sd->addWidget(button("Export EeviCart dumps",[this]{job([this]{return run({"dumps"});});}));
        sd->addWidget(button("Export virtual SD dumps",[this]{job([this]{
            if (!QFile::exists(path("ncard-sd.img"))) { message("Run nrioTool on a virtual cart first.");return false; }
            return run({"dumps","virtual"});
        });}));
        f->addRow("Virtual SD",sd);
#endif
        f->addRow("Raw NAND",button("Import capture to a new virtual cart…",[this]{importCart(false);}));
        f->addRow("Virtual cart",button("Export filesystem and SRAM…",[this] {
            if (!cart()) return;
            auto dst=QFileDialog::getSaveFileName(this,"Save a new logical FAT image",path("volume.img"));
            if (!dst.isEmpty()) job([&]{return !QFile::exists(dst+".sram") &&
                run({"export","nand.bin",chip(),journal(),dst});});
        }));
#ifdef NCARD_FAT_REBUILD
        f->addRow("Recovery",button("Inspect or rebuild a FAT image…",[this] {
            auto src=QFileDialog::getOpenFileName(this,"Select a logical FAT image",root());
            if (src.isEmpty()) return;
            job([&]{
                if (!run({"rebuild",src})) return false;
                if (QMessageBox::question(this,"Rebuild a copy?","Create a new folder with the verified image and recovered fragments?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return true;
                auto dest=QFileDialog::getSaveFileName(this,"Name a new recovery folder",path("Recovered"));
                return dest.isEmpty() || run({"rebuild",src,dest});
            });
        }));
#endif
        auto code=new QLineEdit;
        code->setMaxLength(4);code->setPlaceholderText("Four-letter ID, e.g. UORE");
        f->addRow("Retail NAND",code);
        auto save=[this,code](bool load) {
            if (!cart()) return;
            auto id=code->text().trimmed().toUpper();
            if (id.size()!=4) {message("Enter a four-letter game ID.");return;}
            auto file=load?QFileDialog::getOpenFileName(this,"Select a save",root()):
                QFileDialog::getSaveFileName(this,"New save file",path(id+".sav"));
            if (file.isEmpty()) return;
            QStringList args={"save",load?"import":"export",".",id,file};
            if (load) {
                auto dest=QFileDialog::getSaveFileName(this,"New journal in the cart folder",path(id+".ncs"));
                if (dest.isEmpty()) return;
                args<<dest;
            }
            job([&]{return run(args);});
        };
        auto bar=new QHBoxLayout;
        bar->addWidget(button("Import save…",[save]{save(true);}));
        bar->addWidget(button("Export save…",[save]{save(false);}));
        f->addRow("",bar);
        f->addRow(note("Retail NAND operations use the original changes.ncs. Imports create a separate journal. Select it on the Virtual cart tab to test it."));
    }
    void diagnosticsPage() {
        auto f=tab("Diagnostics","These checks use the original virtual cart journal. Fault tests create a new branch and leave the original intact.");
        f->addRow("USB simulation",button("Test D12 and D14 writers",[this] {
            job([this] {
                for (QString name:{"USB D12","USB D14"}) {
                    if (!play({},"XuluDisk.nds",name)) return false;
                    message(name+" passed.");
                }
                return true;
            });
        }));
        auto lower=new QLineEdit("300000"),upper=new QLineEdit;
        upper->setPlaceholderText("Optional upper address");
        auto slotsRow=new QHBoxLayout;
        slotsRow->addWidget(lower);slotsRow->addWidget(upper);
        f->addRow("Map slots (hex)",slotsRow);
        f->addRow("",button("Verify XOV against cart…",[this,lower,upper]{
            if (!cart()) return;
            auto file=QFileDialog::getOpenFileName(this,"Select an XOV file",root(),"Overlay (*.xov *.XOV)");
            if (file.isEmpty()) return;
            QStringList args={"map",".",file,lower->text()};
            if (!upper->text().isEmpty()) args<<upper->text();
            job([&]{return run(args);});
        }));
        fault->addItem("SRAM · Dead battery","dead");
        fault->addItem("SRAM · Bit decay","decay");
        fault->addItem("NAND · Data bits","data");
        fault->addItem("NAND · Spare bits","spare");
        f->addRow("Simulated fault",fault);
        row->setRange(0,1048575);bits->setRange(1,65536);seed->setRange(0,2147483647);
        auto update=[this] {
            int i=fault->currentIndex();
            row->setEnabled(i>=2); bits->setEnabled(i>0); seed->setEnabled(i>0);
            bits->setMaximum(i==3?512:i==2?16384:65536);
        };
        connect(fault,qOverload<int>(&QComboBox::currentIndexChanged),this,update);update();
        f->addRow("Page",row);f->addRow("Bit count",bits);f->addRow("Seed",seed);
        f->addRow("",button("Create test branch",[this]{
            QStringList args={"fault",".",fault->currentData().toString()};
            if (row->isEnabled()) args<<QString::number(row->value());
            if (bits->isEnabled()) args<<QString::number(bits->value())<<QString::number(seed->value());
            job([&]{return cart() && run(args);});
        }));
    }
public:
    Workbench(QWidget* parent,int page,int id):QDialog(parent),instance(id) {
        setWindowTitle("N-Card Lab");resize(660,630);
        auto main=new QVBoxLayout(this);
        main->setContentsMargins(18,16,18,14);
        auto form=new QHBoxLayout(settings);
        form->setContentsMargins(0,0,0,0);
        auto home=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        folder->setText(prefs.value("workspace",home+"/melonDS/N-Card").toString());
        form->addWidget(new QLabel("Workspace"));form->addWidget(folder);
        form->addWidget(button("Browse…",[this]{
            auto dir=QFileDialog::getExistingDirectory(this,"Choose a workspace",root());
            if (!dir.isEmpty()) {folder->setText(dir);refresh();}
        }));
        form->addWidget(button("Open folder",[this]{
            if (QDir().mkpath(root())) QDesktopServices::openUrl(QUrl::fromLocalFile(root()));
        }));
        connect(folder,&QLineEdit::editingFinished,this,[this]{refresh();});
        main->addWidget(settings);main->addWidget(state);
        // One selector serves both pages, including manually entered ports.
        port=new PortPicker(prefs.value("port").toString());
        auto serial=new QHBoxLayout(portBar);
        serial->setContentsMargins(0,0,0,0);
        serial->addWidget(port,1);
        serial->addWidget(button("Refresh",[this]{port->updatePorts(serialPorts(),true);}));
        port->updatePorts({},true);
        virtualPage();readerPage();filesPage();diagnosticsPage();
#ifdef NCARD_EXPLORER
        drivePage();
#endif
        tabs->setCurrentIndex(page);main->addWidget(tabs,1);
        auto scan=new QTimer(this);
        connect(scan,&QTimer::timeout,this,[this]{
            if (!working && portBar->isVisible() && !port->view()->isVisible() &&
                QApplication::activeModalWidget()==this)
                port->updatePorts(serialPorts());
        });
        scan->start(2000);
        busy->setRange(0,0);busy->hide();main->addWidget(busy);
        log->setReadOnly(true);log->setMaximumBlockCount(300);
        log->setMinimumHeight(78);log->setMaximumHeight(128);
        log->setPlaceholderText("Job progress and results appear here.");
        main->addWidget(log);
        auto bottom=new QDialogButtonBox(QDialogButtonBox::Close);
#ifdef NCARD_EXPLORER
        bottom->addButton(explore,QDialogButtonBox::ActionRole);
        bottom->addButton(eject,QDialogButtonBox::ActionRole);
        explore->hide();eject->hide();
        connect(explore,&QPushButton::clicked,this,[this]{
            if (driveProcess) QDesktopServices::openUrl(QUrl::fromLocalFile(mounted));
        });
        connect(eject,&QPushButton::clicked,this,[this]{
            if (!driveProcess) return;
            message("Eject requested. Keep the reader connected.");
            driveProcess->write("E",1);
        });
#endif
        connect(bottom,&QDialogButtonBox::rejected,this,&Workbench::reject);
        bottom->button(QDialogButtonBox::Close)->setAutoDefault(false);
        main->addWidget(bottom);
        refresh();
    }
};
}
bool inheritControls() {
    const auto input=qEnvironmentVariable("MELONDS_LAB_INPUT").split(',');
    const auto paths=inputPaths();
    if (input.size()!=paths.size()) return false;
    QList<int> values;
    bool mapped=false;
    for (int i=0;i<input.size();++i) {
        bool ok=false;
        const int val=input[i].toInt(&ok);
        if (!ok) return false;
        values << val;
        if (i>0 && !paths[i].contains(".HK_") && val!=-1) mapped=true;
    }
    auto table=Config::GetLocalTable(0);
    for (int i=0;i<paths.size();++i) {
        if (!mapped && i>0 && !paths[i].contains(".HK_")) continue;
        table.SetInt(paths[i].toStdString(),values[i]);
    }
    return mapped;
}

void addMenu(QMenuBar* bar,QWidget* parent,int instance) {
    auto menu=bar->addMenu("&N-Card");
    int i=0;
    QStringList pages={"Virtual cart…","EeviCart…","Files and saves…","Diagnostics…"};
#ifdef NCARD_EXPLORER
    pages<<"Mount drive…";
#endif
    for (QString label:pages) {
        auto action=menu->addAction(label,parent,[parent,i,instance]{Workbench(parent,i,instance).exec();});
        if (!i) action->setShortcut(QKeySequence("Ctrl+Shift+N"));
        ++i;
    }
}
}
