import glob,os,subprocess,re,sys
root=os.getcwd(); d='roms/Neo Geo Pocket Color'
want=['Puyo Pop','Card Fighters 2']
fs=sorted(glob.glob(d+'/*.ng?'))
sel=[]
for w in want:
    m=[f for f in fs if w.lower() in os.path.basename(f).lower()]
    if m: sel.append(m[0])
bios=glob.glob('roms/BIOS/*.ngp')[0]
os.makedirs('build/pc',exist_ok=True)
for rom in sel:
    name=os.path.basename(rom)[:-4]
    env=dict(os.environ,CONSOLE='1')
    r=subprocess.run([sys.executable,'tools/build_player.py',rom,'build/pc'],capture_output=True,text=True,env=env)
    exe=[l for l in r.stdout.splitlines() if l.endswith('.exe')]
    if not exe: print(name,'BUILD FAILED',r.stderr[-200:],flush=True); continue
    exe=exe[-1]
    def run(*a):
        o=subprocess.run([exe,bios,rom,'--frames','2500']+list(a),capture_output=True,text=True).stdout
        m=re.search(r'digest ([0-9A-F]+).*\((\d+) block executions\)',o); return (m.group(1),int(m.group(2))) if m else (None,0)
    a=run(); b=run('--interp')
    print('%-70s recompiled %s (%d blocks)  interp %s  %s'%(name[:70],a[0],a[1],b[0],'IDENTICAL' if a[0]==b[0] and a[0] else 'DIFFER'),flush=True)
print('DONE')
