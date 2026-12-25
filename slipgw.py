#!/usr/bin/env python3
"""
SLIP gateway for ELKS over a serial line, without root or a SLIP driver

ELKS gets to the network through this program, which is the other end of the
line. It works like QEMU's user networking: outgoing TCP connections are made
by this computer, and 10.0.2.2 is this computer itself (127.0.0.1). It answers
pings to 10.0.2.2. Other protocols are not passed on.

  slipgw.py tcp:2323                 emulator, e.g. ./mindset.sh --rs232 tcp:2323
  slipgw.py /dev/tty.usbserial-1 -b 19200    a real serial port, with RTS/CTS
  slipgw.py tcp:2323 -f 2300:23 -f 8080:80   lets programs on this computer
                                     connect to telnetd and httpd on ELKS

On ELKS, type "net start slip". Only Python 3 is needed. To route a whole network
on Linux instead, see slattach.sh.
"""
import argparse, errno, os, selectors, socket, struct, sys, time

END, ESC, ESC_END, ESC_ESC = 0xC0, 0xDB, 0xDC, 0xDD
FIN, SYN, RST, PSH, ACK = 1, 2, 4, 8, 16
MTU = 1024                      # SLIP_MTU of ktcp
MSS = MTU - 40
RTO_MIN, RTO_MAX, TRIES = 1.5, 12.0, 8
BUFFER = 16384                  # most data kept for ELKS per connection


def checksum(d):
    if len(d) & 1:
        d += b'\0'
    s = sum(struct.unpack('!%dH' % (len(d) // 2), d))
    while s >> 16:
        s = (s & 0xFFFF) + (s >> 16)
    return ~s & 0xFFFF


def before(a, b):               # sequence numbers wrap around
    return ((a - b) & 0xFFFFFFFF) >= 0x80000000


class Link:
    """The serial line: SLIP frames in both directions"""

    def __init__(self, name, baud):
        self.name, self.baud = name, baud
        self.out = bytearray()
        self.frame = bytearray()
        self.esc = False
        self.sock = None
        if name.startswith('tcp:'):
            host, _, port = name[4:].rpartition(':')
            self.sock = socket.create_connection((host or '127.0.0.1', int(port)))
            self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.fd = self.sock.fileno()
        else:
            self.fd = os.open(name, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
            self.setup()
        os.set_blocking(self.fd, False)

    def setup(self):
        import termios
        speed = getattr(termios, 'B%d' % self.baud, None)
        if speed is None:
            raise ValueError('speed %d is not supported' % self.baud)
        cc = termios.tcgetattr(self.fd)[6]
        cc[termios.VMIN], cc[termios.VTIME] = 1, 0
        flags = termios.CS8 | termios.CREAD | termios.CLOCAL | termios.CRTSCTS
        termios.tcsetattr(self.fd, termios.TCSANOW, [0, 0, flags, 0, speed, speed, cc])

    def send(self, packet):
        self.out.append(END)
        self.out += packet.replace(b'\xdb', b'\xdb\xdd').replace(b'\xc0', b'\xdb\xdc')
        self.out.append(END)

    def write(self):
        try:
            del self.out[:os.write(self.fd, self.out)]
        except BlockingIOError:
            pass

    def read(self):
        """Return the complete packets, or None at the end"""
        try:
            data = os.read(self.fd, 4096)
        except BlockingIOError:
            return []
        if not data:
            return None
        packets = []
        for c in data:
            if self.esc:
                self.esc = False
                self.frame.append({ESC_END: END, ESC_ESC: ESC}.get(c, c))
            elif c == ESC:
                self.esc = True
            elif c == END:
                if self.frame:
                    packets.append(bytes(self.frame))
                self.frame.clear()
            elif len(self.frame) < 4096:
                self.frame.append(c)
        return packets


class Conn:
    """One TCP connection: ELKS on one side, a socket of this computer on the other"""

    def __init__(self, gw, key, sock):
        self.gw, self.key, self.sock = gw, key, sock
        self.state = 'open'     # connecting, syn, open
        self.una = self.nxt = int(time.time() * 64000) & 0xFFFFFFFF
        self.rcv = 0            # next byte expected from ELKS
        self.win = 0            # window of ELKS
        self.mss = 536
        self.data = bytearray() # to ELKS, from una on
        self.eof = False        # the socket has no more data
        self.fin_sent = False
        self.fin_rcvd = False
        self.out = bytearray()  # to the socket
        self.shut = False
        self.rto, self.srtt = 3.0, None
        self.timer = self.timing = None
        self.tries = 0
        self.last_win = 0

    def name(self):
        a, p, q = self.key
        return '%s:%d <-> ELKS:%d' % (socket.inet_ntoa(a), p, q)

    # to ELKS

    def segment(self, flags, seq, data=b'', options=b''):
        addr, port, elks = self.key
        window = self.last_win = max(0, BUFFER - len(self.out)) if not self.shut else BUFFER
        h = struct.pack('!HHIIBBHHH', port, elks, seq, self.rcv if flags & ACK else 0,
                        (20 + len(options)) << 2, flags, window, 0, 0) + options + data
        pseudo = addr + self.gw.elks + struct.pack('!BBH', 0, 6, len(h))
        h = h[:16] + struct.pack('!H', checksum(pseudo + h)) + h[18:]
        self.gw.ip(addr, 6, h)

    def ack(self):
        self.segment(ACK, self.nxt)

    def syn(self):
        flags = SYN if self.state == 'syn' else SYN | ACK
        self.segment(flags, self.una, options=struct.pack('!BBH', 2, 4, MSS))
        self.nxt = (self.una + 1) & 0xFFFFFFFF
        self.start_timer()

    def start_timer(self):
        self.timer = time.monotonic() + self.rto

    def output(self):
        """Send what the window allows"""
        if self.state != 'open' or self.syn_unacked:
            return
        limit = min(max(self.win, 1), self.gw.window)
        while True:
            sent = (self.nxt - self.una) & 0xFFFFFFFF
            if self.fin_sent:
                break
            n = min(self.mss, len(self.data) - sent, limit - sent)
            # no small pieces while something is unacknowledged
            if n > 0 and (n == self.mss or sent == 0 or
                          (n == len(self.data) - sent and self.eof)):
                if self.win == 0 and self.timer:
                    break       # the timer probes a closed window
                chunk = bytes(self.data[sent:sent + n])
                if self.timing is None:
                    self.timing = ((self.nxt + n) & 0xFFFFFFFF, time.monotonic())
                self.segment(ACK | PSH, self.nxt, chunk)
                self.nxt = (self.nxt + n) & 0xFFFFFFFF
            elif self.eof and sent == len(self.data):
                self.segment(ACK | FIN, self.nxt)
                self.nxt = (self.nxt + 1) & 0xFFFFFFFF
                self.fin_sent = True
            else:
                break
            if self.timer is None:
                self.start_timer()

    def timeout(self):
        self.tries += 1
        if self.tries > TRIES:
            self.close('no answer from ELKS', reset=True)
            return
        self.gw.log(2, 'send again', self.name())
        self.rto = min(self.rto * 2, RTO_MAX)
        self.timing = None
        if self.syn_unacked:
            self.syn()
            return
        self.nxt = self.una
        self.fin_sent = False
        self.timer = None
        self.output()

    # from ELKS

    def input(self, seq, ack, flags, window, data):
        reply = False
        if flags & RST:
            self.close('reset by ELKS')
            return
        if self.state == 'syn':
            if flags & (SYN | ACK) != SYN | ACK or ack != self.nxt:
                return
            self.rcv = (seq + 1) & 0xFFFFFFFF
            self.state = 'open'
            reply = True
        elif flags & SYN:
            if self.state == 'open' and self.syn_unacked:
                self.syn()      # our answer got lost
            return
        if self.state == 'connecting':
            return
        if flags & ACK and before(self.una, ack) and not before(self.nxt, ack):
            n = (ack - self.una) & 0xFFFFFFFF
            if self.syn_unacked:
                self.syn_unacked = False
                self.nxt = ack
                n -= 1
            del self.data[:n]
            self.una = ack
            self.tries = 0
            if self.timing and not before(ack, self.timing[0]):
                rtt = time.monotonic() - self.timing[1]
                self.srtt = rtt if self.srtt is None else self.srtt * .75 + rtt * .25
                self.rto = min(max(self.srtt * 2.5, RTO_MIN), RTO_MAX)
                self.timing = None
            self.timer = None
            if self.una != self.nxt:
                self.start_timer()
        if flags & ACK:
            if window and not self.win:
                self.tries = 0
            self.win = window
        if data or flags & FIN:
            reply = True
            skip = (self.rcv - seq) & 0xFFFFFFFF
            if seq == self.rcv or (before(seq, self.rcv) and skip < len(data)):
                if seq != self.rcv:
                    data = data[skip:]
                if len(self.out) + len(data) <= BUFFER:
                    self.rcv = (self.rcv + len(data)) & 0xFFFFFFFF
                    if not self.shut:
                        self.out += data
                    if flags & FIN and not self.fin_rcvd:
                        self.rcv = (self.rcv + 1) & 0xFFFFFFFF
                        self.fin_rcvd = True
                    self.flush()
        if self.closed:
            return
        before_nxt = self.nxt
        self.output()
        if reply and self.nxt == before_nxt:
            self.ack()
        self.finish()
        self.gw.watch(self)

    # the socket

    closed = False
    syn_unacked = False

    def flush(self):
        if self.out and self.state == 'open':
            try:
                del self.out[:self.sock.send(self.out)]
            except BlockingIOError:
                pass
            except OSError as e:
                self.close(e.strerror, reset=True)
                return
        if self.fin_rcvd and not self.out and not self.shut:
            self.shut = True
            try:
                self.sock.shutdown(socket.SHUT_WR)
            except OSError:
                pass

    def event(self, mask):
        if self.state == 'connecting':
            err = self.sock.getsockopt(socket.SOL_SOCKET, socket.SO_ERROR)
            if err:
                self.close(os.strerror(err), reset=True)
                return
            self.gw.log(1, 'connected', self.name())
            self.state = 'open'
            self.syn_unacked = True
            self.syn()
            self.gw.watch(self)
            return
        if mask & selectors.EVENT_WRITE:
            self.flush()
            if not self.closed and self.last_win < MSS and len(self.out) < BUFFER // 2:
                self.ack()      # the window is open again
        if not self.closed and mask & selectors.EVENT_READ:
            try:
                d = self.sock.recv(BUFFER - len(self.data))
                self.data += d
                self.eof = not d
            except BlockingIOError:
                pass
            except OSError as e:
                self.close(e.strerror, reset=True)
                return
            self.output()
        if not self.closed:
            self.finish()
            self.gw.watch(self)

    def finish(self):
        if self.fin_sent and self.una == self.nxt and self.shut and not self.closed:
            self.close('closed')

    def close(self, why, reset=False):
        if self.closed:
            return
        self.closed = True
        self.gw.log(1, why, self.name())
        if reset:
            if self.state == 'connecting':
                self.segment(RST | ACK, 0)
            else:
                self.segment(RST | ACK, self.nxt)
        self.gw.drop(self)


class Gateway:
    def __init__(self, a):
        self.link = Link(a.line, a.baud)
        self.elks = socket.inet_aton(a.elks)
        self.me = socket.inet_aton(a.gateway)
        self.window, self.verbose = a.window, a.verbose
        self.conns, self.old = {}, {}
        self.id = 0
        self.port = 40000 + int(time.time()) % 20000
        self.sel = selectors.DefaultSelector()
        for f in a.forward:
            host, _, elks = f.partition(':')
            first, _, last = host.partition('-')
            for i in range(int(last or first) - int(first) + 1):
                s = socket.create_server(('127.0.0.1', int(first) + i))
                s.setblocking(False)
                self.sel.register(s, selectors.EVENT_READ, int(elks or first) + i)

    def log(self, level, *words):
        if self.verbose >= level:
            print(time.strftime('%H:%M:%S'), *words, file=sys.stderr, flush=True)

    def ip(self, source, protocol, data):
        self.id = (self.id + 1) & 0xFFFF
        h = struct.pack('!BBHHHBBH4s4s', 0x45, 0, 20 + len(data), self.id, 0, 64,
                        protocol, 0, source, self.elks)
        self.link.send(h[:10] + struct.pack('!H', checksum(h)) + h[12:] + data)

    def packet(self, p):
        """A packet from ELKS"""
        size = (p[0] & 15) * 4
        if len(p) < 20 or p[0] >> 4 != 4 or size < 20 or checksum(p[:size]):
            self.log(2, 'bad packet of', len(p), 'bytes')
            return
        length = struct.unpack('!H', p[2:4])[0]
        if length > len(p):
            self.log(2, 'short packet')
            return
        source, target, d = p[12:16], p[16:20], p[size:length]
        if p[9] == 1 and len(d) >= 8 and d[0] == 8 and target == self.me and not checksum(d):
            d = b'\0\0\0\0' + d[4:]
            self.ip(target, 1, d[:2] + struct.pack('!H', checksum(d)) + d[4:])
        elif p[9] == 6 and len(d) >= 20:
            if checksum(source + target + struct.pack('!BBH', 0, 6, len(d)) + d):
                self.log(2, 'bad TCP checksum')
                return
            self.tcp(target, d)

    def tcp(self, target, d):
        elks, port, seq, ack, off, flags, window = struct.unpack('!HHIIBBH', d[:16])
        data = d[(off >> 4) * 4:]
        key = (target, port, elks)
        c = self.conns.get(key)
        if flags & SYN and not flags & ACK and not flags & RST:
            if c and (seq + 1) & 0xFFFFFFFF != c.rcv:
                c.close('replaced')
                c = None
            if not c:
                self.connect(key, seq, window, d)
                return
        if c:
            if flags & SYN:
                self.options(c, d)
            c.input(seq, ack, flags, window, data)
        elif not flags & RST:
            end = (seq + len(data) + bool(flags & FIN)) & 0xFFFFFFFF
            c = Conn(self, key, None)
            c.rcv = end
            if self.old.get(key) == ack:
                c.segment(ACK, ack)     # our last acknowledgment got lost
            else:
                c.segment(RST | ACK, ack)

    @staticmethod
    def options(c, d):
        o = d[20:(d[12] >> 4) * 4]
        while len(o) >= 2 and o[0]:
            if o[0] == 1:
                o = o[1:]
                continue
            if o[0] == 2 and len(o) >= 4:
                c.mss = min(MSS, max(64, struct.unpack('!H', o[2:4])[0]))
            o = o[max(o[1], 2):]

    def connect(self, key, seq, window, d):
        host = '127.0.0.1' if key[0] == self.me else socket.inet_ntoa(key[0])
        s = socket.socket()
        s.setblocking(False)
        c = Conn(self, key, s)
        c.rcv, c.win, c.state = (seq + 1) & 0xFFFFFFFF, window, 'connecting'
        self.options(c, d)
        self.conns[key] = c
        self.old.pop(key, None)
        err = s.connect_ex((host, key[1]))
        if err not in (0, errno.EINPROGRESS):
            c.close(os.strerror(err), reset=True)
        else:
            self.watch(c)

    def accept(self, listener, elks):
        s, _ = listener.accept()
        s.setblocking(False)
        self.port = self.port + 1 if self.port < 60000 else 40000
        c = Conn(self, (self.me, self.port, elks), s)
        c.state = 'syn'
        c.syn_unacked = True
        self.conns[c.key] = c
        self.log(1, 'connecting', c.name())
        c.syn()

    def watch(self, c):
        """Wait for what the socket of a connection is ready for"""
        if c.closed:
            return
        mask = 0
        if c.state == 'connecting' or (c.state == 'open' and c.out):
            mask = selectors.EVENT_WRITE
        if c.state == 'open' and not c.eof and len(c.data) < BUFFER:
            mask |= selectors.EVENT_READ
        now = self.sel.get_map().get(c.sock)
        if not mask:
            if now:
                self.sel.unregister(c.sock)
        elif not now:
            self.sel.register(c.sock, mask, c)
        elif now.events != mask:
            self.sel.modify(c.sock, mask, c)

    def drop(self, c):
        if c.sock and c.sock in self.sel.get_map():
            self.sel.unregister(c.sock)
        self.conns.pop(c.key, None)
        self.old[c.key] = c.nxt
        if len(self.old) > 64:
            del self.old[next(iter(self.old))]
        if c.sock:
            c.sock.close()

    def run(self):
        self.sel.register(self.link.fd, selectors.EVENT_READ, self.link)
        while True:
            self.sel.modify(self.link.fd, selectors.EVENT_READ |
                            (selectors.EVENT_WRITE if self.link.out else 0), self.link)
            timers = [c.timer for c in self.conns.values() if c.timer]
            wait = max(0, min(timers) - time.monotonic()) if timers else None
            for k, mask in self.sel.select(wait):
                if isinstance(k.data, int):
                    self.accept(k.fileobj, k.data)
                elif isinstance(k.data, Conn):
                    if not k.data.closed:
                        k.data.event(mask)
                else:
                    if mask & selectors.EVENT_WRITE:
                        self.link.write()
                    if mask & selectors.EVENT_READ:
                        packets = self.link.read()
                        if packets is None:
                            return
                        for p in packets:
                            self.packet(p)
            now = time.monotonic()
            for c in list(self.conns.values()):
                if c.timer and c.timer <= now and not c.closed:
                    c.timeout()


def main():
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('line', help='tcp:[HOST:]PORT of the emulator, or a serial port')
    p.add_argument('-b', '--baud', type=int, default=19200, help='speed of a serial port')
    p.add_argument('-f', '--forward', action='append', default=[], metavar='PORT[-LAST][:ELKS]',
                   help='pass connections to this port of 127.0.0.1 on to ELKS')
    p.add_argument('-w', '--window', type=int, default=MSS, metavar='BYTES',
                   help='most data on its way to ELKS per connection (default %(default)s)')
    p.add_argument('--elks', default='10.0.2.15', help='address of ELKS')
    p.add_argument('--gateway', default='10.0.2.2', help='address of this computer')
    p.add_argument('-v', '--verbose', action='count', default=0,
                   help='show connections, twice also lost packets')
    a = p.parse_args()
    try:
        Gateway(a).run()
        print('the line was closed', file=sys.stderr)
    except (OSError, ValueError) as e:
        sys.exit('slipgw: %s' % e)
    except KeyboardInterrupt:
        pass


if __name__ == '__main__':
    main()
