#!/usr/bin/env python3
"""check_shadow_links.py - every method and field of a shadowed stock class that the unit's
other classes refer to must exist in our build with the same name and descriptor, or the
HMI fails with NoSuchMethodError / NoSuchFieldError when that code runs.

Nested classes of a shadowed class are left out as referrers: this fork's compiler numbers
anonymous classes and names synthetic accessors differently from Audi's javac, so a shadowed
class always ships with all its nested classes from one build, and Audi's own nested classes
of it (for example Outer$2$1) are no longer created by anything.

Usage: check_shadow_links.py <stock-classes-dir> <compiled-or-jar-classes-dir>
"""
import os, re, subprocess, sys
stock, ours = sys.argv[1], sys.argv[2]
def members(path):
    out = subprocess.run(['javap','-p','-s',path],capture_output=True,text=True).stdout.splitlines()
    m=set(); cls=None
    for i,l in enumerate(out):
        d=re.match(r'\s+descriptor: (\S+)',l)
        if d:
            decl=out[i-1].strip()
            if '(' in decl:
                n=decl[:decl.index('(')].split()[-1]
                if '.' in n: n='<init>'
            elif decl.startswith('static {}'): n='<clinit>'
            else: n=decl.rstrip(';').split()[-1]
            m.add(n+':'+d.group(1))
    return m
shadowed=[]
for r,_,fs in os.walk(ours):
    for f in fs:
        if f.endswith('.class'):
            rel=os.path.relpath(os.path.join(r,f),ours)
            if os.path.isfile(os.path.join(stock,rel)): shadowed.append(rel[:-6])
ours_m={c:members(os.path.join(ours,c+'.class')) for c in shadowed}
ours_all=set()
for r,_,fs in os.walk(ours):
    for f in fs:
        if f.endswith('.class'): ours_all.add(os.path.relpath(os.path.join(r,f),ours)[:-6])
tops=set(c.split('$')[0] for c in shadowed)
# stock classes mentioning a shadowed class (prefilter by bytes)
names=sorted(set(c.encode() for c in shadowed))
cands=[]
for r,_,fs in os.walk(os.path.join(stock,'de')):
    for f in fs:
        if not f.endswith('.class'): continue
        p=os.path.join(r,f); rel=os.path.relpath(p,stock)[:-6]
        if rel in ours_all: continue
        if rel.split('$')[0] in tops: continue      # an orphaned nested class of a shadowed class
        b=open(p,'rb').read()
        if any(n in b for n in names): cands.append(p)
bad=0; refs=0
for p in cands:
    for line in subprocess.run(['javap','-v',p],capture_output=True,text=True).stdout.splitlines():
        m=re.match(r'\s+#\d+ = (Methodref|InterfaceMethodref|Fieldref)\s+\S+\s+// (.*)$',line)
        if not m: continue
        ref=m.group(2).strip()
        owner,rest=ref.split('.',1); owner=owner.strip('"')
        if owner not in ours_m: continue
        name,desc=rest.split(':',1); name=name.strip('"'); refs+=1
        # inherited members are fine if not declared in ours but in a superclass; check ours first, then stock's own declaration
        if name+':'+desc in ours_m[owner]: continue
        if name+':'+desc not in members(os.path.join(stock,owner+'.class')): continue  # inherited in stock too
        print('MISSING in ours: %s.%s %s  <- %s' % (owner,name,desc,os.path.relpath(p,stock))); bad+=1
print('  shadow links: %d references from %d stock classes into %d shadowed classes, missing: %d' % (refs,len(cands),len(shadowed),bad))
sys.exit(1 if bad else 0)
