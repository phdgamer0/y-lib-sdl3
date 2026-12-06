#!/usr/bin/env python3
"""Read SDL3's public headers into gen/api.json: every function (header, return type, parameters, doc comment),
enum, flag and constant. usage: python3 gen/parse.py <SDL source folder>"""
import json, os, re, sys

src = sys.argv[1]
inc = os.path.join(src, 'include', 'SDL3')
SKIP_HEADERS = {'SDL_test', 'SDL_opengl', 'SDL_opengles', 'SDL_egl', 'SDL_main_impl', 'SDL_oldnames', 'SDL_begin_code',
                'SDL_close_code', 'SDL_platform_defines', 'SDL_intrin', 'SDL_copying', 'SDL_revision', 'SDL_dlopennote'}
FN = re.compile(r'/\*\*((?:(?!\*/).)*?)\*/\s*extern\s+SDL_DECLSPEC\s+(.*?)\s*SDLCALL\s+(\w+)\s*\((.*?)\)\s*(?:SDL_\w+(?:\([^)]*\))?\s*)*;', re.S)
DEFINE = re.compile(r'^#define\s+(SDL_[A-Za-z0-9_]+|SDLK_\w+)\s+(.+?)\s*(?:/\*.*)?$', re.M)


def split_params(p):
    p = ' '.join(p.split())
    if p in ('void', ''):
        return []
    out, depth, cur = [], 0, ''
    for ch in p:
        if ch == '(':
            depth += 1
        elif ch == ')':
            depth -= 1
        if ch == ',' and depth == 0:
            out.append(cur.strip())
            cur = ''
        else:
            cur += ch
    out.append(cur.strip())
    res = []
    for x in out:
        x = re.sub(r'\b(SDL_(?:IN|OUT|INOUT)_\w+\([^)]*\)|SDL_PRINTF_FORMAT_STRING|SDL_SCANF_FORMAT_STRING|SDL_WPRINTF_VARARG_FUNC\w*)\s*', '', x)
        if x == '...':
            res.append({'type': '...', 'name': '...'})
            continue
        m = re.match(r'^(.*?)(\w+)(\s*\[[^\]]*\])?$', x)
        t, n, arr = m.group(1).strip(), m.group(2), m.group(3)
        if not t:  # unnamed parameter
            t, n = x, ''
        if arr:
            t += ' *'
        res.append({'type': ' '.join(t.replace('*', ' * ').split()).replace('* *', '**'), 'name': n})
    return res


def clean_doc(d):
    lines = [re.sub(r'^\s*\*\s?', '', l) for l in d.split('\n')]
    text = '\n'.join(lines).strip()
    first = re.split(r'\n\s*\n', text)[0]
    params = dict(re.findall(r'\\param\s+(\w+)\s+((?:(?!\\param|\\returns|\\threadsafety|\\since|\\sa)[\s\S])*)', text))
    ret = re.search(r'\\returns\s+((?:(?!\\param|\\threadsafety|\\since|\\sa)[\s\S])*)', text)
    return {'brief': ' '.join(first.split()), 'params': {k: ' '.join(v.split()) for k, v in params.items()},
            'returns': ' '.join(ret.group(1).split()) if ret else ''}


api = {'functions': [], 'defines': [], 'enums': [], 'structs': [], 'typedefs': []}
for h in sorted(os.listdir(inc)):
    base = h[:-2]
    if not h.endswith('.h') or any(base.startswith(s) for s in SKIP_HEADERS):
        continue
    text = open(os.path.join(inc, h), encoding='utf-8', errors='replace').read()
    for m in FN.finditer(text):
        doc, ret, name, params = m.groups()
        api['functions'].append({'header': base, 'name': name, 'returnType': ' '.join(ret.replace('*', ' * ').split()).replace('* *', '**'),
                                 'params': split_params(params), 'doc': clean_doc(doc)})
    for m in DEFINE.finditer(text):
        api['defines'].append({'header': base, 'name': m.group(1), 'value': m.group(2).strip()})
    for m in re.finditer(r'typedef\s+enum\s+(\w+)\s*\{(.*?)\}\s*(\w+)\s*;', text, re.S):
        vals = []
        for line in re.sub(r'^\s*#.*$', '', re.sub(r'/\*.*?\*/', '', m.group(2), flags=re.S), flags=re.M).split(','):
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            vals.append(line.split('=')[0].strip())
        api['enums'].append({'header': base, 'name': m.group(3), 'values': [v for v in vals if re.match(r'^\w+$', v)]})
    for m in re.finditer(r'typedef\s+struct\s+(\w+)\s*\{((?:[^{}]|\{[^{}]*\})*)\}\s*(\w+)\s*;', text, re.S):
        body = re.sub(r'/\*.*?\*/|//[^\n]*', '', m.group(2), flags=re.S)
        fields = []
        for decl in body.split(';'):
            decl = ' '.join(decl.split())
            if not decl or decl.startswith('#') or '{' in decl:
                if '{' in decl:
                    fields.append({'type': 'UNION', 'name': decl})
                continue
            decl = re.sub(r'^#\w+.*?(?= [A-Za-z])', '', decl).strip()
            parts = [x.strip() for x in decl.split(',')]
            fm = re.match(r'^(.*?)(\**\s*\w+)\s*(\[[^\]]*\])?$', parts[0])
            if not fm:
                continue
            base_t = fm.group(1).strip()
            for k, part in enumerate(parts):
                pm = re.match(r'^(\**)\s*(\w+)\s*(\[[^\]]*\])?$', part if k else (fm.group(2) + (fm.group(3) or '')))
                if not pm:
                    continue
                t = base_t + (' ' + pm.group(1) if pm.group(1) else '')
                fields.append({'type': ' '.join(t.replace('*', ' * ').split()).replace('* *', '**') + (pm.group(3) or ''), 'name': pm.group(2)})
        api['structs'].append({'header': base, 'name': m.group(3), 'fields': fields})
    for m in re.finditer(r'typedef\s+union\s+(\w+)\s*\{(.*?)\}\s*(\w+)\s*;', text, re.S):
        body = re.sub(r'/\*.*?\*/|//[^\n]*', '', m.group(2), flags=re.S)
        api['structs'].append({'header': base, 'name': m.group(3), 'union': True, 'fields': [
            {'type': ' '.join(d.split()[:-1]), 'name': d.split()[-1].split('[')[0]} for d in (x.strip() for x in body.split(';')) if d]})
    for m in re.finditer(r'typedef\s+([\w ]+?\s*\**)\s*(SDL_\w+)\s*;', text):
        api['typedefs'].append({'header': base, 'name': m.group(2), 'type': ' '.join(m.group(1).split())})
json.dump(api, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'api.json'), 'w'), indent=1)
print(len(api['functions']), 'functions,', len(api['enums']), 'enums,', len(api['defines']), 'defines')
