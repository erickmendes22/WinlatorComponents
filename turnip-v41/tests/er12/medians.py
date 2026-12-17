import glob,csv,statistics
for control in ('base','er11'):
 rows=[r for f in sorted(glob.glob(control+'-*.csv')) for r in csv.DictReader(open(f))]
 print(control,'vs er12   n   CPU old/new us   RTT old/new us')
 for n in [1,8,32,128,256]:
    group=[r for r in rows if int(r['n'])==n]
    assert len(group)==30
    print(n,*[round(statistics.median(float(r[k]) for r in group),4) for k in ('old_cpu_us','new_cpu_us','old_rtt_us','new_rtt_us')])
