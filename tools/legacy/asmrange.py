import sys,re
lo,hi=int(sys.argv[1],16),int(sys.argv[2],16)
for l in open(r'C:\Users\Carpool\Desktop\RecoPocket_Project\rip\last_blade\z80_driver.asm'):
    m=re.search(r';\s+([0-9A-F]{4})\b',l)
    if m and lo<=int(m.group(1),16)<hi: print(l.rstrip()[:62])
    elif l.startswith('L_') and lo<=int(l[2:6],16)<hi: print(l.rstrip())
