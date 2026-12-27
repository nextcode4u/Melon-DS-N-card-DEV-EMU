import sys,re,statistics as st
text=open(sys.argv[1],errors='replace').read()
rows=[(int(a,16)>>28,int(s),int(t))for a,s,t in re.findall('BENCH ([0-9a-f]+) ([0-9]+) ([0-9]+)',text)]
if not rows: print('no observations');quit()
for b in (0,1):
 for s in (0,4):
  r=[t for bank,sel,t in rows if (bank,sel)==(b,s)]
  if r:print(b,s,len(r),min(r),st.median(r),max(r),st.median(r)/33.513982)
prev=0; mismatch=0
for b,s,t in rows:
 mismatch+=s!=4*(b!=prev)
 prev=b
print(len(rows),'discrepancies',mismatch)
print('selections',len(re.findall('c1 083[02]0000',text)))
print('sum switched us',sum(t for b,s,t in rows if s)/33.513982)
