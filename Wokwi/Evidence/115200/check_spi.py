from pathlib import Path
import csv
root=Path(__file__).resolve().parent
for test in ('status','read','four'):
    pins={}; windows=[]; active=None; payload=bytearray()
    for line in (root/(test+'.vcd')).read_text().splitlines():
        if line.startswith('#'): t=int(line[1:])
        if len(line)!=2 or line[0] not in '01':continue
        v,k=line
        pins[k]=v
        if k in "$%&'" and t:
            if v=='0':
                assert active is None
                active=ord(k)-36
                bits=['','']
                start=t
            elif active is not None:
                assert active==ord(k)-36 and len(bits[0])%8==0
                if bits[0]: windows.append((start,active,*[int(b,2).to_bytes(len(b)//8,'big') for b in bits]))
                active=None
        if line=='1!' and active is not None:
            assert sum(pins.get(c)=='0' for c in "$%&'")==1
            for i,pin in enumerate('"#'):bits[i]+=pins[pin]
    assert len(windows)%2==0
    rows=[];polls=reads=0
    for cmd,resp in zip(windows[::2],windows[1::2]):
        t,s,tx,_=cmd
        _,cs,dummy,rx=resp
        c=(tx[0]>>4)&3
        assert s==cs==tx[0]>>6 and not any(dummy)
        n=int.from_bytes(rx[1:3],'big')
        ok=rx[0]==tx[0]&240
        if len(tx)==3:
            assert ok and tx[0]&15==4 and tx[1:]==rx[1:3] and len(rx)==3+n
            assert rx[3:]==bytes((i^(i>>8)^(61*s+17*c))&255 for i in range(n))
            payload.extend(rx);reads+=1
        else:
            assert len(tx)==1 and tx[0]&15==0 and len(rx)==3
            polls+=ok
        rows.append([t,s,c,tx.hex(),rx[:3].hex(),len(rx)-3,ok])
    print(test,polls,reads,len(payload)-3*reads,'bytes',len(rows)-polls-reads,'rejected',rows[:2],rows[-1])
    if test=='four':
        assert polls==64 and reads==12 and payload==(root/'capture.bin').read_bytes()
        assert [(r[1],r[2],r[4]) for r in rows[-16:]]==[(i//4,i%4,f'{i*16:02x}0000') for i in range(16)]
    if test=='read':assert reads==1 and len(payload)==531 and rows[-1][4]=='200000'
    if test=='status':assert polls and all(r[4]=='200210' for r in rows if r[-1])
    with (root/(test+'.csv')).open('w') as f:
        w=csv.writer(f);w.writerow(['time_ns','slave','channel','request_hex','response_header_hex','payload_bytes','accepted']);w.writerows(rows)
