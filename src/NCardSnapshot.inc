// SPDX-License-Identifier: GPL-3.0-or-later
// Checkpoints use little-endian scalar fields and never serialize host pointers.
// The immutable image is identified once. Only changed pages accompany it.
std::vector<NCard::Byte> NCard::Snapshot()
{
    if (ioError || !Identify() || overlay.size() > (MaxState - Save - 256 * 1024) / (Record + 4))
        return {};
    uint64_t total = 0;
    for (const auto& item : erased)
        if ((total += item.second) > 1000000) return {};
    std::vector<Byte> out;
    out.reserve(Save + overlay.size() * (Record + 4) + erased.size() * 8 + 8192);
    auto word = [&](uint32_t v)
    {
        const size_t at = out.size();
        out.resize(at + 4);
        put(out.data() + at, v);
    };
    auto wide = [&](uint64_t v)
    {
        word(v);
        word(v >> 32);
    };
    auto copy = [&](const auto &v) { out.insert(out.end(), v.begin(), v.end()); };
    word(0x3153434e);
    word(chip);
    word(pages);
    word(baseSum);
    word(unsigned(mode));
    word(unsigned(setup));
    word(unsigned(operation));
    word(handoff | (window << 1) | (failed << 2) | (selected << 3) | (wel << 4) | (unsigned(model) << 5));
    word(destination);
    word(row);
    word(col);
    word(map);
    word(pending);
    word(saveSize);
    word(spiPos);
    word(spiOp);
    word(stripeAddr);
    wide(readyAt);
    wide(programAttempts);
    wide(eraseAttempts);
    wide(Programs);
    wide(Erases);
    wide(Commands);
    wide(Mapped);
    wide(SaveWrites);
    wide(Unknown);
    wide(BusyPolls);
    wide(EarlyCommands);
    for (auto n : sequence)
        wide(n);
    for (auto n : counts)
        wide(n);
    for (auto t : latency)
    {
        word(t.low);
        word(t.median);
        word(t.high);
    }
    word(failProgram);
    word(failErase);
    word(wearLimit);
    word(cutPercent);
    copy(save);
    copy(staged);
    copy(queued);
    word(erased.size());
    for (auto &e : erased)
    {
        word(e.first);
        word(e.second);
    }
    word(overlay.size());
    for (auto &e : overlay)
    {
        word(e.first);
        copy(e.second);
    }
    if (retail.slot) {
        word(0x31444e52); // RND1
        word(retail.slot); word(retail.window); word(retail.address);
        word(retail.used); word(retail.enabled);
        copy(retail.buffer);
    }
    if(out.size()+4>MaxState)return {};
    word(hash(out.data(), out.size()));
    return out;
}

// Materialize a standalone NCD1 branch. No truncation or reuse of an
// earlier session, including on repeated loads of the same state.
bool NCard::Fork()
{
    if (original.empty())
        return true;
    for (unsigned i = 1; i <= 9999; ++i)
    {
        branch = original + ".fork-" + std::to_string(i);
#ifdef _WIN32
        int fd = _sopen(branch.c_str(), _O_BINARY | _O_RDWR | _O_CREAT | _O_EXCL, _SH_DENYRW,
                        _S_IREAD | _S_IWRITE);
        if (fd >= 0)
        {
            log = _fdopen(fd, "r+b");
            if (!log)
            {
                _close(fd);
                return false;
            }
        }
#else
        log = std::fopen(branch.c_str(), "w+bx");
        if (log && flock(fileno(log), LOCK_EX | LOCK_NB))
            return false;
#endif
        if (log)
            break;
        if (errno != EEXIST)
            return false;
    }
    if (!log)
        return false;
    Byte hdr[16] = {'N', 'C', 'D', '1'};
    put(hdr + 4, chip);
    put(hdr + 8, pages);
    put(hdr + 12, baseSum);
    if (std::fwrite(hdr, 1, 16, log) != 16)
        return false;
    for (auto &e : erased)
        for (unsigned i = 0; i < e.second; ++i)
            if (!RecordChange(e.first * block, nullptr, 0))
                return false;
    for (auto &e : overlay)
        if (!RecordChange(e.first, e.second.data(), Record))
            return false;
    for (unsigned off = 0; off < Save; off += Main)
        if (!RecordChange(SaveKey + off, save.data() + off, Main))
            return false;
    std::fprintf(stderr, "NCard: restored into %s (original overlay preserved)\n", branch.c_str());
    return true;
}

std::unique_ptr<NCard> NCard::Restore(const std::vector<Byte> &bytes)
{
    if (bytes.size() < Save + 2 * Record + 4 || bytes.size() > MaxState ||
        le(bytes.data() + bytes.size() - 4) != hash(bytes.data(), bytes.size() - 4) || !Identify())
        return {};
    const size_t end = bytes.size() - 4;
    size_t at = 0;
    bool ok = true;
    auto word = [&]() -> uint32_t
    {
        if (end - at < 4)
        {
            ok = false;
            return 0;
        }
        at += 4;
        return le(bytes.data() + at - 4);
    };
    auto wide = [&]()
    {
        uint64_t lo = word();
        return lo | (uint64_t(word()) << 32);
    };
    auto copy = [&](auto &v)
    {
        if (end - at < v.size())
        {
            ok = false;
            return;
        }
        std::memcpy(v.data(), bytes.data() + at, v.size());
        at += v.size();
    };
    if (word() != 0x3153434e || word() != chip || word() != pages || word() != baseSum)
        return {};
    auto d = std::unique_ptr<NCard>(new NCard);
    d->badBlock = badBlock;
    d->weakPage = weakPage;
    d->chip = chip;
    d->model = model;
    d->pages = pages;
    d->block = block;
    d->baseSum = baseSum;
    d->identified = true;
    d->original = original;
    d->trace = trace;
    unsigned m = word(), s = word(), op = word(), flags = word();
    if (m > unsigned(Mode::Status) || s > unsigned(Setup::Board) || op > unsigned(Pending::Erase) ||
        (flags >> 5) != unsigned(model))
        return {};
    d->mode = Mode(m);
    d->setup = Setup(s);
    d->operation = Pending(op);
    d->handoff = flags & 1;
    d->window = flags & 2;
    d->failed = flags & 4;
    d->selected = flags & 8;
    d->wel = flags & 16;
    d->destination = word();
    d->row = word();
    d->col = word();
    d->map = word();
    d->pending = word();
    d->saveSize = word();
    d->spiPos = word();
    d->spiOp = word();
    d->stripeAddr = word();
    if (d->destination >= pages || (op == unsigned(Pending::Erase) && d->destination % block) ||
        (d->selected && d->row >= pages) || d->map > 0xffffff || d->pending > 0xffffff ||
        (d->saveSize != 512 && d->saveSize != 65536 && d->saveSize != Save) || d->spiPos >= Save ||
        d->stripeAddr > Save)
        return {};
    d->readyAt = wide();
    d->programAttempts = wide();
    d->eraseAttempts = wide();
    d->Programs = wide();
    d->Erases = wide();
    d->Commands = wide();
    d->Mapped = wide();
    d->SaveWrites = wide();
    d->Unknown = wide();
    d->BusyPolls = wide();
    d->EarlyCommands = wide();
    for (auto &n : d->sequence)
        n = wide();
    for (auto &n : d->counts)
        n = wide();
    for (auto &t : d->latency)
    {
        t.low = word();
        t.median = word();
        t.high = word();
        if (t.low > t.median || t.median > t.high)
            return {};
    }
    d->failProgram = word();
    d->failErase = word();
    d->wearLimit = word();
    d->cutPercent = word();
    if (d->cutPercent > 99)
        return {};
    copy(d->save);
    copy(d->staged);
    copy(d->queued);
    unsigned n = word();
    if (!ok || n > pages / block || n > (end - at) / 8)
        return {};
    uint64_t total = 0;
    while (n--)
    {
        unsigned key = word(), count = word();
        if (key >= pages / block || !count || (total += count) > 1000000 ||
            !d->erased.emplace(key, count).second)
            return {};
    }
    n = word();
    if (!ok || uint64_t(n) * (Record + 4) > end - at)
        return {};
    while (n--)
    {
        unsigned key = word();
        if ((key >= pages && !validRetailKey(key)) || d->overlay.count(key))
            return {};
        copy(d->overlay[key]);
    }
    if(ok && at<end) {
        if(end-at!=24+Main || word()!=0x31444e52)return {};
        auto &r=d->retail;
        r.slot=word(); r.window=word(); r.address=word(); r.used=word();
        unsigned enabled=word();
        if(!r.slot || r.slot>=RetailCount || enabled>1 || r.used>Main)return {};
        const auto& profile=RetailProfiles[r.slot];
        if((r.window && (r.window%Window || r.window-profile.base>=profile.size)) ||
            (r.address && (r.address%Main || r.address-r.window>=Window || !enabled)) ||
            (r.used && !r.address) || (enabled && !r.window))return {};
        r.enabled=enabled;
        copy(r.buffer);
    }
    if (!ok || at != end || !d->Fork())
        return {};
    d->base = base;
    base = nullptr;
    operation = Pending::None;
    return d;
}
