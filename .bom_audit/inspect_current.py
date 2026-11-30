import re,json,zipfile,pathlib,collections,xml.etree.ElementTree as E
root=pathlib.Path.cwd();work=root/'.bom_audit'
def parse(s):
 stack=[];out=[]
 for m in re.finditer(r'"(?:\\.|[^"\\])*"|[()]|[^\s()]+',s):
  t=m.group()
  if t=='(':stack.append([])
  elif t==')':
   a=stack.pop();(stack[-1] if stack else out).append(a)
  else:stack[-1].append(json.loads(t) if t.startswith('"') else t)
 return out[0]
def sub(a,k):return [x for x in a if isinstance(x,list) and x and x[0]==k]
def first(a,k,default=''):return sub(a,k)[0][1] if sub(a,k) else default
def props(a):return {x[1]:x[2].strip() for x in sub(a,'property')}
parts=[];files=[]
def visit(path):
 if path in files:return
 files.append(path);s=path.read_text(encoding='utf-8');a=parse(s)
 for x in sub(a,'symbol'):
  p=props(x);ref=p.get('Reference','')
  if ref.startswith('#'):continue
  p.update(file=str(path.relative_to(root)),lib=first(x,'lib_id'),in_bom=first(x,'in_bom','yes'),dnp=first(x,'dnp','no'),on_board=first(x,'on_board','yes'),unit=first(x,'unit','1'),uuid=first(x,'uuid'))
  needle='(property "Reference" '+json.dumps(ref,ensure_ascii=False)
  at=s.find(needle);p['line']=s[:at].count('\n')+1 if at>=0 else 1
  parts.append(p)
 for x in sub(a,'sheet'):visit(path.parent/props(x)['Sheetfile'])
visit(root/'hw/ECE445L_Lab7/ECE445L_Lab7.kicad_sch')
pcbpath=root/'hw/ECE445L_Lab7/ECE445L_Lab7.kicad_pcb';pcb=[]
for x in sub(parse(pcbpath.read_text(encoding='utf-8')),'footprint'):
 p=props(x);p.update(footprint=x[1],attr=sub(x,'attr')[0][1:] if sub(x,'attr') else [],pads=[z[1:4] for z in sub(x,'pad')]);pcb.append(p)
n={'s':'http://schemas.openxmlformats.org/spreadsheetml/2006/main'};books={}
with zipfile.ZipFile(root/'Lab7BOM_orders.xlsx') as z:
 ss=[''.join(t.itertext()) for t in E.fromstring(z.read('xl/sharedStrings.xml')).findall('s:si',n)] if 'xl/sharedStrings.xml' in z.namelist() else []
 rels={r.get('Id'):r.get('Target') for r in E.fromstring(z.read('xl/_rels/workbook.xml.rels'))}
 for sh in E.fromstring(z.read('xl/workbook.xml')).findall('s:sheets/s:sheet',n):
  f=rels[sh.get('{http://schemas.openxmlformats.org/officeDocument/2006/relationships}id')];f=f.lstrip('/') if f.startswith('/') else 'xl/'+f
  a=E.fromstring(z.read(f));rows=[]
  for r in a.findall('s:sheetData/s:row',n):
   d={'row':int(r.get('r'))};forms={}
   for c in r:
    col=re.sub(r'\d','',c.get('r'));v=c.find('s:v',n);text=v.text if v is not None else ''.join(c.find('s:is',n).itertext()) if c.find('s:is',n) is not None else ''
    if c.get('t')=='s':text=ss[int(text)]
    if text not in ['',None]:d[col]=text
    if c.find('s:f',n) is not None:forms[col]=dict(c.find('s:f',n).attrib,text=c.find('s:f',n).text)
   if forms:d['formulas']=forms
   if len(d)>1:rows.append(d)
  books[sh.get('name')]=rows
data={'parts':parts,'pcb':pcb,'books':books,'schematic_files':[str(p.relative_to(root)) for p in files]}
(work/'current.json').write_text(json.dumps(data,ensure_ascii=False,indent=2),encoding='utf-8')
print('BOOK ROWS')
for name,rows in books.items():
 print('SHEET',name)
 for r in rows:
  if r['row']>=155 or r.get('B') or (r.get('A') not in [None,'0']):print(json.dumps(r,ensure_ascii=False))
print('\nSCHEMATIC GROUPS')
g=collections.defaultdict(list)
for p in parts:g[(p['Value'],p.get('Manufacturer_Part_Number',p.get('P/N','')),p['Footprint'],p['in_bom'],p['dnp'])].append(p['Reference'])
for k,v in g.items():print(json.dumps(k,ensure_ascii=False),len(v),', '.join(v))
