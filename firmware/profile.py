# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 Jason (Freakdesign)

"""Strict, dependency-free panel profile compiler."""
import hashlib
import json
import re
from pathlib import Path


def load(path):
    raw = Path(path).read_bytes()
    p = json.loads(raw)
    def text(v, maximum=32):
        if not isinstance(v, str) or not 1 <= len(v) <= maximum or not v.isascii() or any(ord(c) < 32 or ord(c)>126 for c in v):
            raise ValueError('Invalid bounded ASCII text')
    def name(v):
        text(v)
        if not re.fullmatch(r'[a-z0-9][a-z0-9.-]*', v):
            raise ValueError('Invalid logical identifier')
    if set(p) != {'device', 'board', 'power', 'role', 'pages'}:
        raise ValueError('Unexpected profile fields')
    name(p['device']); name(p['role'])
    if p['board'] not in {'waveshare-c6-amoled-1.8', 'waveshare-s3-lcd-2.8c'} or p['power'] != 'usb':
        raise ValueError('Only the validated USB board profile is supported; battery sleep is not implemented')
    if not isinstance(p['pages'], list) or not 1 <= len(p['pages']) <= 4:
        raise ValueError('Expected 1-4 pages')
    if p['board']=='waveshare-s3-lcd-2.8c':
        if len(p['pages'])!=1 or p['pages'][0].get('actions'):
            raise ValueError('Round pilot requires one display-only page')
        tile=p['pages'][0].get('tiles',[])
        clock=p['pages'][0].get('layout')=='clock-energy'
        if len(tile)!=(4 if clock else 1) or not re.fullmatch(r'(100|[0-9]{1,2}(\.[0-9])?)%',str(tile[0].get('demo',''))):
            raise ValueError('Round gauge demo must be a percentage from 0 to 100')
        if clock:
            if not re.fullmatch(r'[0-9]{1,2}(\.[0-9])?kW',tile[1].get('demo','')) or not re.fullmatch(r'-?[0-9]{1,2}(\.[0-9])?kW',tile[2].get('demo','')) or tile[3].get('demo') not in ('on','off'):
                raise ValueError('Clock requires home kW, battery kW (negative charging), and grid on/off')
            if len({t.get('source') for t in tile})!=4:raise ValueError('Clock sources must be distinct')
    metrics=json.loads((Path(__file__).parent/'font-metrics.json').read_text())['fonts']
    def fits(value,size,width):
        advances=metrics[str(size)]['advances_16ths']
        if sum(advances[ord(c)-32] for c in value)/16>width:
            raise ValueError('Text exceeds physical layout width; shorten the label')
    events = set()
    for page in p['pages']:
        clock=p['board']=='waveshare-s3-lcd-2.8c' and page.get('layout')=='clock-energy'
        if set(page) != ({'title', 'tiles', 'actions','layout'} if clock else {'title', 'tiles', 'actions'}):
            raise ValueError('Unexpected page fields')
        text(page['title'], 22); fits(page['title'],36,324)
        if len(page['tiles']) != (4 if clock else 1) or len(page['actions']) > 2:
            raise ValueError('Each page needs one main tile and at most two actions')
        for tile in page['tiles']:
            if set(tile) != {'label', 'source', 'demo'}:
                raise ValueError('Unexpected tile fields')
            text(tile['label'], 20); name(tile['source']); text(tile['demo'], 32)
            fits(tile['label'],36,320); fits(tile['demo'],48,320)
        for action in page['actions']:
            if set(action) != {'label', 'event'}:
                raise ValueError('Unexpected action fields')
            text(action['label'], 16); name(action['event']); fits(action['label'],32,148)
            if action['event'] in events:
                raise ValueError('Duplicate action event')
            events.add(action['event'])
    p['hash'] = hashlib.sha256(raw).hexdigest()
    return p


def generate(p, destination):
    q = json.dumps
    pages = []
    for page in p['pages']:
        tiles = ','.join('{'+','.join(q(t[k]) for k in ('label', 'source'))+'}' for t in page['tiles'])
        actions = ','.join('{'+q(a['label'])+','+q(a['event'])+'}' for a in page['actions']) or '{NULL,NULL}'
        pages.append('{'+q(page['title'])+', {'+tiles+'}, {'+actions+'}, '+str(len(page['actions']))+'}')
    output = '#pragma once\n#define PANEL_DEVICE '+q(p['device'])+'\n#define PANEL_PROFILE_HASH '+q(p['hash'])+'\n#define PANEL_PAGE_COUNT '+str(len(pages))+'\nstatic const panel_page_t pages[] = {\n'+',\n'.join(pages)+'\n};\n'
    Path(destination).parent.mkdir(parents=True, exist_ok=True)
    Path(destination).write_text(output)
