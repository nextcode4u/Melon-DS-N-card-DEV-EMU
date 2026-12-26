// SPDX-License-Identifier: GPL-3.0-or-later
// Scripted host for the NRIO Slot-2 mass-storage guest. No physical USB
// endpoints, passthrough, OS volume mounts or host file writes.
class NCardWriter
{
    struct Packet
    {
        unsigned ep;
        std::vector<u8> bytes;
    };
    const bool d12;
    const bool roundtrip = std::getenv("MELONDS_NCARD_USB_TEST") &&
                           !std::strcmp(std::getenv("MELONDS_NCARD_USB_TEST"), "1") &&
                           (!std::getenv("MELONDS_NCARD_STATE") || !*std::getenv("MELONDS_NCARD_STATE"));
    std::vector<u8> trial;
    unsigned sent = 0;
    // Follow the LBA 0 check with an unaligned, eight-sector transfer on
    // synthetic volumes with enough reserved space. Only volatile carts.
    bool bulk = false;
    unsigned TransferSize() const { return bulk ? 4096 : 512; }
    bool awaiting = false;
    u16 regs[128]{}, type[32]{};
    unsigned ep = 0, cmd = 0, pos = 0, len = 0, irq = 0, phase = 0, pause = 0, age = 0;
    bool setup = false, connected = false;
    std::vector<u8> rx, tx, reply;
    std::deque<Packet> packets;
    void Raise(unsigned index) { irq |= 1u << (index + (d12 ? 0 : 10)); }
    void Send(bool control, std::vector<u8> data)
    {
        setup = control;
        rx = std::move(data);
        pos = 0;
        if (control)
            irq |= d12 ? 1 : 256;
        else
            Raise(4);
    }
    void Queue()
    {
        if (packets.size() < 16)
            packets.push_back({ep, tx});
        tx.clear();
    }
    void SCSI(u8 opcode, u8 length, u32 count)
    {
        std::vector<u8> cbw(31);
        cbw[0] = 0x55;
        cbw[1] = 0x53;
        cbw[2] = 0x42;
        cbw[3] = 0x43;
        cbw[4] = phase;
        cbw[8] = count;
        cbw[9] = count >> 8;
        cbw[12] = opcode == 0x2a || !count ? 0 : 0x80;
        cbw[14] = length;
        cbw[15] = opcode;
        if (opcode == 0x12)
            cbw[19] = 36;
        if (opcode == 0x28 || opcode == 0x2a)
        {
            cbw[20] = bulk ? 1 : 0;
            cbw[23] = count / 512;
        }
        if (opcode == 0x1b)
            cbw[19] = 2;
        awaiting = true;
        reply.clear();
        Send(false, std::move(cbw));
    }
    void Fail(const char *reason)
    {
        std::fprintf(stderr, "NCard USB: stopped phase %u: %s\n", phase, reason);
        phase = 99;
    }
    void Consume(const Packet &p)
    {
        const auto &b = p.bytes;
        Raise(p.ep);
        if (phase == 2 || phase == 4)
        {
            reply.insert(reply.end(), b.begin(), b.end());
            if (reply.size() < (phase == 2 ? 18u : 32u))
                return;
            if (reply[1] != (phase == 2 ? 1 : 2))
                return Fail("unexpected descriptor");
            std::fprintf(stderr, "NCard USB: descriptor %u length %zu\n", reply[1], reply.size());
            if (d12)
                Raise(0);
            ++phase;
            pause = 4;
            reply.clear();
        }
        else if (phase >= 6 && phase <= 11)
        {
            if (p.ep != 5)
                return;
            if (b.size() == 13 && !std::memcmp(b.data(), "USBS", 4))
            {
                unsigned expected = phase == 6                    ? 36
                                    : phase == 7                  ? 8
                                    : (phase == 8 || phase == 10) ? TransferSize()
                                                                  : 0;
                if ((phase == 9 && sent != TransferSize()) || b[4] != phase || b[5] || b[6] || b[7] || b[8] ||
                    b[9] || b[10] || b[11] || b[12] != 0 || reply.size() != expected)
                    return Fail("bad command status or length");
                if (phase == 7 && (reply[4] || reply[5] || reply[6] != 2 || reply[7]))
                    return Fail("bad sector size");
                if (phase == 8 && (reply[510] != 0x55 || reply[511] != 0xaa))
                    return Fail("no boot signature");
                static const char *names[] = {"INQUIRY",
                                              "READ CAPACITY",
                                              "READ(10) LBA 0",
                                              "WRITE(10) RAM only",
                                              "READ(10) verification",
                                              "EJECT"};
                if (phase == 8 && roundtrip)
                {
                    if (std::memcmp(reply.data() + 3, "DSGBAFLS", 8))
                        return Fail("test requires lab FAT image");
                    trial = reply;
                    trial[39] ^= 1; // change the synthetic FAT volume serial, only in RAM
                }
                if (phase == 10 && trial != reply)
                    return Fail("readback differs");
                std::fprintf(stderr, "NCard USB: %s passed (%u bytes)\n", names[phase - 6],
                             phase == 9 ? unsigned(sent) : expected);
                awaiting = false;
                if (phase == 10 && !bulk && (reply[14] + 256 * reply[15]) >= 9)
                {
                    bulk = true;
                    trial.resize(TransferSize());
                    for (unsigned i = 0; i < trial.size(); ++i)
                        trial[i] = u8((i * 31) ^ (i >> 8));
                    sent = 0;
                    phase = 9;
                }
                else
                    phase = (phase == 8 && !roundtrip) ? 12 : phase + 1;
                pause = 4;
            }
            else if (reply.size() + b.size() <= TransferSize())
                reply.insert(reply.end(), b.begin(), b.end());
            else
                Fail("oversize response");
        }
    }

  public:
    explicit NCardWriter(bool legacy) : d12(legacy)
    {
        std::fprintf(stderr, "NCard USB: D%s virtual writer attached\n", d12 ? "12" : "14");
    }
    bool Passed() const { return roundtrip && phase == 12; }
    bool Tick()
    {
        if (!connected || (!d12 && !(regs[12] & 8)))
            return false;
        if (irq)
            return true;
        if (pause)
        {
            --pause;
            return false;
        }
        if (!packets.empty())
        {
            auto p = std::move(packets.front());
            packets.pop_front();
            Consume(p);
            age = 0;
        }
        else if (++age > 240 && phase != 12 && phase != 99)
            Fail("guest timeout");
        else
            switch (phase)
            {
            case 0:
                irq = d12 ? 64 : 1;
                phase = 1;
                pause = 4;
                break;
            case 1:
                Send(true, {128, 6, 0, 1, 0, 0, 18, 0});
                phase = 2;
                break;
            case 3:
                Send(true, {0, 5, 1, 0, 0, 0, 0, 0});
                pause = 5;
                phase = 30;
                break;
            case 30:
                Send(true, {128, 6, 0, 2, 0, 0, 32, 0});
                phase = 4;
                break;
            case 5:
                Send(true, {0, 9, 1, 0, 0, 0, 0, 0});
                pause = 6;
                phase = 50;
                break;
            case 50:
                phase = 6;
                SCSI(0x12, 6, 36);
                break;
            case 7:
                if (!awaiting)
                    SCSI(0x25, 10, 8);
                break;
            case 8:
                if (!awaiting)
                    SCSI(0x28, 10, TransferSize());
                break;
            case 9:
                if (!awaiting)
                {
                    SCSI(0x2a, 10, TransferSize());
                    pause = 3;
                }
                else if (sent < TransferSize())
                {
                    unsigned end = sent + (d12 ? 64 : 512);
                    Send(false, std::vector<u8>(trial.begin() + sent, trial.begin() + end));
                    sent = end;
                }
                break;
            case 10:
                if (!awaiting)
                    SCSI(0x28, 10, TransferSize());
                break;
            case 11:
                if (!awaiting)
                    SCSI(0x1b, 6, 0);
                break;
            }
        return irq != 0;
    }
    u16 Read(u32 address)
    {
        unsigned a = address & 0x1ffffff;
        if (d12)
        {
            if (a != 0x1fdfffe)
                return 0xffff;
            if (cmd == 0xfd)
                return pos++ == 0 ? 0x12 : pos == 2 ? 0x10 : 0xff;
            if (cmd == 0xf4)
            {
                unsigned v = irq & 255;
                irq >>= 8;
                return v;
            }
            if (cmd < 6)
                return rx.empty() ? 0 : 1;
            if ((cmd & 0xf8) == 0x40)
                return setup && cmd == 0x40 ? 33 : 1;
            if ((cmd & 0xf8) == 0x80)
                return rx.empty() ? 0 : 32;
            if (cmd == 0xf0)
            {
                unsigned i = pos++;
                return i == 0 ? 0 : i == 1 ? rx.size() : i - 2 < rx.size() ? rx[i - 2] : 0;
            }
            return 255;
        }
        unsigned reg = a >> 17;
        switch (reg)
        {
        case 0x70:
            return 0x8200;
        case 0x72:
            return 0x15;
        case 0x18:
            return irq;
        case 0x1a:
            return irq >> 16;
        case 8:
            return type[ep];
        case 0x1c:
            return rx.size();
        case 0x20:
        {
            unsigned value = 0;
            if (pos < rx.size())
                value = rx[pos++];
            if (pos < rx.size())
                value |= rx[pos++] << 8;
            return value;
        }
        default:
            return regs[reg];
        }
    }
    void Write(u32 address, u16 value)
    {
        unsigned a = address & 0x1ffffff;
        if (d12)
        {
            if (a == 0x1fffffe)
            {
                cmd = value & 255;
                pos = 0;
                if (cmd < 6)
                    ep = cmd;
                if (cmd == 0xf2)
                {
                    rx.clear();
                    setup = false;
                }
                if (cmd == 0xfa)
                    Queue();
            }
            else if (a == 0x1fdfffe)
            {
                if (cmd == 0xf3 && pos == 0)
                    connected = value & 16;
                if (cmd == 0xf0 && pos >= 2 && tx.size() < 64)
                    tx.push_back(value);
                ++pos;
            }
            return;
        }
        unsigned reg = a >> 17;
        switch (reg)
        {
        case 0x18:
            irq &= ~unsigned(value);
            return;
        case 0x1a:
            irq &= ~(unsigned(value) << 16);
            return;
        case 0x0c:
            connected = value & 1;
            break;
        case 0x2c:
            ep = value & 31;
            break;
        case 8:
            type[ep] = value;
            break;
        case 0x1c:
            len = value;
            tx.clear();
            break;
        case 0x20:
            if (len && len <= 512)
            {
                tx.push_back(value);
                if (tx.size() < len)
                    tx.push_back(value >> 8);
                if (tx.size() == len)
                {
                    Queue();
                    len = 0;
                }
            }
            break;
        }
        regs[reg] = value;
    }
};
