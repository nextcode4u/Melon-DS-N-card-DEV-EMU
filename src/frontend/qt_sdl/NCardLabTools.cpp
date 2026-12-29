// SPDX-License-Identifier: GPL-3.0-or-later
#include "NCardLab.h"
#include "NCard.h"
#include "NCardEevi.h"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <vector>
#ifdef NCARD_EEVI_SERVICE
#include "eevi-battery.h"
#endif
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "eevi-sd.h"
#endif

extern "C" int ncImage(int,char**);
int ncFirmware(int,char**), ncFault(int,char**), ncMap(int,char**);
int ncSave(int,char**), ncVolume(int,char**), ncProbe(int,char**);
#ifdef NCARD_FAT_REBUILD
int ncRebuild(int,char**);
#endif

// Full interleaved captures and paired main/spare dumps are copied to a
// fresh staging directory, then validated without altering the source.
static int importNand(int argc,char **argv)
{
    if (argc!=4 && argc!=5) return 2;
    bool valid=false;
    unsigned id=QString::fromLatin1(argv[1]).toUInt(&valid,16);
    unsigned rows=melonDS::NDSCart::EeviReader::pageCount(id);
    if (!valid || !rows) return 2;
    QFile mainFile(QString::fromLocal8Bit(argv[2]));
    QFile spare(argc==5 ? QString::fromLocal8Bit(argv[4]) : QString());
    const qint64 stride=argc==5?2048:2112;
    auto dest=QString::fromLocal8Bit(argv[3]);
    if (QFileInfo::exists(dest) || !mainFile.open(QFile::ReadOnly) || mainFile.size()!=rows*stride ||
        (argc==5 && (!spare.open(QFile::ReadOnly) || spare.size()!=rows*64LL))) {
        std::fputs("Check the chip ID and file lengths. Main-only captures require a matching full spare file.\n",stderr);
        return 2;
    }
    QTemporaryDir tmp(".import-XXXXXX");
    if (!tmp.isValid()) return 2;
    QFile out(tmp.filePath("nand.bin"));
    if (!out.open(QFile::WriteOnly|QFile::NewOnly)) return 2;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    for (unsigned row=0;row<rows;row+=512) {
        QByteArray chunk=mainFile.read(512*stride);
        if (chunk.size()!=512*stride) return 2;
        if (argc==5) {
            auto extra=spare.read(512*64);
            if (extra.size()!=512*64) return 2;
            QByteArray records;
            records.reserve(512*2112);
            for (int j=0;j<512;j++) {
                records.append(chunk.constData()+j*2048,2048);
                records.append(extra.constData()+j*64,64);
            }
            chunk.swap(records);
        }
        if (out.write(chunk)!=chunk.size()) return 2;
        hash.addData(chunk);
    }
    if (!mainFile.atEnd() || (argc==5 && !spare.atEnd()) || !out.flush()) return 2;
    out.close();
    QCryptographicHash check(QCryptographicHash::Sha256);
    if (!out.open(QFile::ReadOnly) || !check.addData(&out) || hash.result()!=check.result()) return 2;
    out.close();
    QFile info(tmp.filePath("id.txt"));
    if (!info.open(QFile::WriteOnly) || info.write("0x"+QByteArray::number(id,16))<0 || !info.flush()) return 2;
    info.close();
    const auto base=QDir::current().relativeFilePath(tmp.path()).toLocal8Bit();
    if (!melonDS::NDSCart::NCard::Open((base+"/nand.bin").constData(),id,(base+"/changes.ncs").constData())) return 2;
    if (!QDir().rename(tmp.path(),dest)) return 2;
    tmp.setAutoRemove(false);
    std::puts("Verified and imported cartridge copy.");
    return 0;
}

#ifdef NCARD_EXPLORER
int runDrive(int,char**);
#endif
int NCardLab::worker(int argc,char **argv) try
{
    if (argc<1) return 2;
    const auto op=argv[0];
#ifdef NCARD_EXPLORER
    if (!strcmp(op,"drive")) return runDrive(argc,argv);
#endif
    if (!strcmp(op,"import")) return importNand(argc,argv);
    if (!strcmp(op,"image")) return ncImage(argc,argv);
    if (!strcmp(op,"install")) return ncFirmware(argc,argv);
    if (!strcmp(op,"fault")) return ncFault(argc,argv);
    if (!strcmp(op,"map")) return ncMap(argc,argv);
    if (!strcmp(op,"save")) return ncSave(argc,argv);
    if (!strcmp(op,"export") && argc==5) return ncVolume(argc,argv);
    if (!strcmp(op,"probe")) return ncProbe(argc,argv);
#ifdef NCARD_FAT_REBUILD
    if (!strcmp(op,"rebuild")) return ncRebuild(argc,argv);
#endif
#ifdef NCARD_EEVI_SERVICE
    if (!strcmp(op,"battery") && (argc==2 || argc==3))
        return melonDS::NDSCart::EeviBattery::run(argv[1],argc==3?argv[2]:nullptr);
#endif
#ifdef _WIN32
    if (!strcmp(op,"dumps")) {
        if (argc==2) {
            unsigned total=0;
            if (!eevi::exportImage(std::filesystem::absolute("ncard-sd.img"),total)) return 1;
            if (!total) std::puts("No completed dumps found.");
            return 0;
        }
        return eevi::exportDumps();
    }
#endif
    std::fputs("Unsupported N-Card operation or arguments.\n",stderr);
    return 2;
} catch (const std::exception& e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
