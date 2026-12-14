import glob,os,subprocess,sys
from concurrent.futures import ThreadPoolExecutor
BIOS=os.path.abspath(glob.glob('roms/BIOS/*.ngp')[0]); roms=sorted(glob.glob('roms/Neo Geo Pocket Color/*.ngc'))
frames=sys.argv[1]; os.makedirs('build/cov',exist_ok=True)
def run(i):
    subprocess.run([os.path.abspath('build/coverage.exe'),BIOS,os.path.abspath(roms[i]),frames,os.path.abspath('build/cov/r%03d'%i)],capture_output=True)
    return i
with ThreadPoolExecutor(6) as e:
    for i in e.map(run,range(len(roms))): pass
print('done',len(roms))
