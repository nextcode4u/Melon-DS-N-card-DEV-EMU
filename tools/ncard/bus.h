#pragma once
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../../src/NCard.h"
#ifdef NDEBUG
#error This test utility requires assertions enabled
#endif
#include <cassert>
#include <cstring>
#include <fstream>
using melonDS::NDSCart::NCard;
using Byte = uint8_t;
struct Bus
{
    std::unique_ptr<NCard> dev;
    Byte buf[512]{};
    void cmd(Byte op, Byte arg = 0, uint32_t value = 0, Byte extra = 0)
    {
        Byte c[] = {op,    arg, Byte(value), Byte(value >> 8), Byte(value >> 16), Byte(value >> 24),
                    extra, 0};
        assert(dev->Start(c, buf, 4) == 0);
    }
    void raw(Byte op) { cmd(0xd1, 0x61, op); }
    void select(unsigned page, unsigned column = 0)
    {
        cmd(0xd1, 0x55, column | (page << 16), page >> 16);
    }
    void data(unsigned n)
    {
        Byte c[8] = {0xd0};
        std::memset(buf, 255, n);
        assert(dev->Start(c, buf, n) == 0);
    }
    void program(unsigned page, Byte start)
    {
        raw(0x80);
        select(page);
        for (int i = 0; i < 4; i++)
        {
            Byte c[8] = {0xd3};
            c[7] = start + i;
            for (unsigned k = 0; k < 512; k++)
                buf[k] = start + i + k + 1;
            assert(dev->Start(c, buf, 512) == 1);
            dev->Finish(c, buf, 512);
        }
        for (int i = 0; i < 16; i++)
            cmd(0xd1, 0x44, 0x01234567 + i);
        raw(0x10);
        cmd(0xc2);
        assert(buf[0] == 128);
        raw(0x70);
        data(4);
        assert(buf[0] == 192);
    }
    void readRecord(unsigned page, Byte *data, Byte *spare)
    {
        raw(0);
        select(page);
        raw(0x30);
        for (unsigned i = 0; i < 2048; i += 512)
        {
            this->data(512);
            memcpy(data + i, buf, 512);
        }
        this->data(64);
        memcpy(spare, buf, 64);
    }
    void programRecord(unsigned page, const Byte *data, const Byte *spare)
    {
        raw(0x80);
        select(page);
        for (unsigned i = 0; i < 2048; i += 512)
        {
            Byte cmd[8] = {0xd3};
            cmd[7] = data[i];
            memcpy(buf, data + i + 1, 511);
            buf[511] = 255;
            assert(dev->Start(cmd, buf, 512) == 1);
            dev->Finish(cmd, buf, 512);
        }
        for (unsigned i = 0; i < 64; i += 4)
        {
            uint32_t word;
            memcpy(&word, spare + i, 4);
            cmd(0xd1, 0x44, word);
        }
        raw(0x10);
    }
    void erase(unsigned row)
    {
        raw(0x60);
        cmd(0xd1, 0x53, row);
        raw(0xd0);
    }
    void control(uint32_t address)
    {
        Byte c[] = {
            0xc1, Byte(address >> 24), Byte(address >> 16), Byte(address >> 8), Byte(address), 0, 0, 0};
        assert(dev->Start(c, buf, 4) == 0);
    }
    Byte spi(std::initializer_list<Byte> bytes)
    {
        unsigned i = 0;
        Byte result = 0;
        for (auto b : bytes)
        {
            result = dev->SPI(b, i, i + 1 == bytes.size());
            ++i;
        }
        return result;
    }
};
