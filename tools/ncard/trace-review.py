#!/usr/bin/env python3
"""Summarize observed N-Card requests without copying paths or payloads."""
import argparse
from collections import Counter
import json
import re


def review(lines):
    requests, commits, exceptions = Counter(), Counter(), Counter()
    previous = pending = None
    transitions = 0
    unknown = early = None
    for line in lines:
        if 'NCard:' not in line:
            continue
        if 'NCard: attached ID' in line:
            previous = pending = None
        match = re.search(r'NCard: #\d+ c1 ([0-9a-f]{8}) ', line)
        if match:
            value = match[1]
            if value.startswith('07'):
                pending = None
            elif value.startswith('08'):
                pending = value[2:]
            elif value.startswith('09') and pending:
                requests[pending] += 1
                transitions += int(previous is not None and previous != pending)
                previous, pending = pending, None
        match = re.search(r'NCard: NAND save ([A-Z0-9]{4}) commit ', line)
        if match:
            commits[match[1]] += 1
        match = re.search(r'unhandled ([0-9a-f]+).*?reason=([\w-]+) chip=([0-9a-f]+) addr=([0-9a-f]+)', line)
        if match:
            exceptions[' '.join(match.groups())] += 1
        match = re.search(r'unknown=(\d+)(?: early=(\d+))?', line)
        if match:
            if match[2] is not None:
                early = max(early or 0, int(match[2]))
            unknown = max(unknown or 0, int(match[1]))
    if not (requests or commits or exceptions or unknown is not None):
        raise ValueError('No usable N-Card trace records')
    return dict(source='emulator', requested_slots=requests, changed_requests=transitions,
                nand_commits=commits, logged_exceptions=exceptions,
                peak_unknown=unknown, peak_early=early)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('trace', type=argparse.FileType('r', errors='replace'))
    print(json.dumps(review(parser.parse_args().trace), indent=2, sort_keys=True))
