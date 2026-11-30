import json,re,collections,pathlib
d=json.loads(pathlib.Path('.bom_audit/current.json').read_text(encoding='utf-8'))
p={x['Reference']:x for x in d['parts'] if x['in_bom']=='yes' and x['dnp']=='no'};pcb={x.get('Reference'):x for x in d['pcb']}
def splitrefs(s):
 out=[];cur='';level=0
 for c in s:
  if c==',' and level==0:out.append(cur.strip());cur='';continue
  cur+=c
  if c=='{':level+=1
  elif c=='}':level-=1
 if cur.strip():out.append(cur.strip())
 return out
covered=set()
for r in d['books']['Parts']:
 if not r.get('B') or r['row']<6:continue
 refs=splitrefs(r['B']);found=[p[x] for x in refs if x in p];missing=[x for x in refs if x not in p];covered.update(x for x in refs if x in p)
 groups=collections.defaultdict(list)
 for x in found:groups[(x['Value'],x.get('Manufacturer_Part_Number',''),x['Footprint'])].append(x['Reference'])
 print('BOM',r['row'],r.get('A'),r.get('D'),'missing_refs',missing)
 for k,v in groups.items():print(' CURRENT',len(v),k,', '.join(v))
print('\nUNCOVERED ACTIVE SCHEMATIC PARTS')
for ref in sorted(set(p)-covered):
 x=p[ref];print(ref,x['Value'],x.get('Manufacturer_Part_Number',''),x['Footprint'],x['file'],x['line'])
print('\nPCB VS SCHEMATIC FOOTPRINT DIFFERENCES')
for ref,x in p.items():
 if ref not in pcb:print('ABSENT PCB',ref,x['Value'],x['Footprint'])
 elif pcb[ref]['footprint']!=x['Footprint']:print('DIFFERENT PCB',ref,'SCH',x['Footprint'],'PCB',pcb[ref]['footprint'])
print('\nIMPORTANT PART DETAILS')
for ref in ['U_{3V3DC}1','U1','F1','F2','C_{pi}2','C_{b}17','C_{b}18','C_{b}19','R_{vref}1','R_{Choke}13','R_{Choke}14','R_{PU}4','R_{PU}5','M_{latch}1','M1','J_{USB-C}1','J_{flash}1','D1','D2','C_{y}1']:
 x=next((x for x in d['parts'] if x['Reference']==ref),None);print(json.dumps(x,ensure_ascii=False))
print('\nBOM COST CHECKS')
for r in d['books']['Parts']:
 try:qty=float(r['A']);unit=float(r['I']);total=float(r['J'])
 except (ValueError,KeyError):continue
 if abs(qty*unit-total)>1e-8:print(r['row'],'qty',qty,'unit',unit,'total',total,'product',qty*unit,'formula',r.get('formulas',{}).get('J'))
