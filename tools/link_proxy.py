"""TCP delay proxy for the link cable: forwards both directions of one connection with a fixed one-way delay plus uniform jitter.
usage: python link_proxy.py LISTEN_PORT UPSTREAM_PORT ONE_WAY_MS [JITTER_MS] [DROP_AFTER_S]
Delay applies only after the first F8 (gameplay) frame has crossed the proxy, so menu navigation timing is unaffected. The first connection accepted is relayed to 127.0.0.1:UPSTREAM_PORT. Order is preserved (a cable never reorders). DROP_AFTER_S closes both sides abruptly after that many seconds (cable pulled)."""
import socket, sys, threading, time, random, heapq
lp, up, ow = int(sys.argv[1]), int(sys.argv[2]), float(sys.argv[3]) / 1000
jit = float(sys.argv[4]) / 1000 if len(sys.argv) > 4 else 0.0
drop = float(sys.argv[5]) if len(sys.argv) > 5 else 0.0
ls = socket.socket(); ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); ls.bind(('127.0.0.1', lp)); ls.listen(1)
a, _ = ls.accept(); b = socket.create_connection(('127.0.0.1', up))
for s in (a, b): s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
stats = {'ab': 0, 'ba': 0}; dead = threading.Event(); live = threading.Event()
def pump(src, dst, tag):
    q = []; lock = threading.Lock(); last = [0.0]
    def reader():
        try:
            while not dead.is_set():
                d = src.recv(4096)
                if not d: break
                if not live.is_set() and len(d) >= 2 and 0xF8 in d[1::2]: live.set(); print('proxy: gameplay frames seen, delay on')
                t = time.time() + ((ow + random.uniform(0, jit)) if live.is_set() else 0)
                with lock:
                    t = max(t, last[0]); last[0] = t; heapq.heappush(q, (t, len(stats), d)); stats[tag] += len(d)
        except OSError: pass
        dead.set()
    threading.Thread(target=reader, daemon=True).start()
    while not dead.is_set():
        with lock: item = heapq.heappop(q) if q and q[0][0] <= time.time() else None
        if item:
            try: dst.sendall(item[2])
            except OSError: break
        else: time.sleep(0.0005)
    dead.set()
threading.Thread(target=pump, args=(a, b, 'ab'), daemon=True).start()
threading.Thread(target=pump, args=(b, a, 'ba'), daemon=True).start()
t0 = time.time()
while not dead.is_set():
    if drop and time.time() - t0 > drop:
        for s in (a, b): s.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, b'\x01\x00\x00\x00\x00\x00\x00\x00'); s.close()
        print('proxy: cable pulled at %.1f s' % (time.time() - t0)); break
    time.sleep(0.05)
print('proxy bytes a->b %d b->a %d' % (stats['ab'], stats['ba']))
