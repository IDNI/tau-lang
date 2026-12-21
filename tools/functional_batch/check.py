"""Compare output files, error behavior and dispatch against the supplied Tau."""
import sys, tempfile, subprocess, os
from pathlib import Path

batch,tau=map(str,map(Path,sys.argv[1:3]))
x='i1[t]:bv[8]'
y='o1[t]:bv[8]'
one='{ #x01 }:bv[8]'
zero='{ #x00 }:bv[8]'
feed='0\n1\n2\n255\n'
cases=[
 ('wrap',f'{y} = ({x} + {one})',feed,True),
 ('subtract',f'{y} = ({x} - {one})',feed,True),
 ('min',f'{y} = min({x}, {one})',feed,True),
 ('guard',f'(({x} = {zero}) -> ({y} = {one})) && (!({x} = {zero}) -> ({y} = {x}))',feed,True),
 ('divide',f'{y} = ({one} / {x})',feed,True),
 ('constant',f'{y} = ({x} - {x})',feed,False),
 ('unsupported',f'{y} = ({x} % {one})',feed,False),
 ('nonfunctional',f'({y} = {x}) || ({y} = {zero})',feed,False),
 ('partial',f'({x} != {zero}) -> ({y} = {x})','1\n2\n',False),
 ('redundant',f'({y} = {x}) && ({y} = {x})',feed,False),
 ('cyclic',f'({y} = {y}) && ({y} = {x})',feed,False),
 ('temporal',f'{y} = i1[t-1]:bv[8]',feed,False),
 ('space before offset',f'{y} = i1 [t]:bv[8]',feed,False),
 ('malformed',f'{y} = ({x} + )',feed,False),
 ('input error',f'{y} = {x}','1\nz\n',False),
 ('out of range',f'{y} = {x}','1\n256\n',False),
 ('end without newline',f'{y} = {x}','1\n2',False),
 ('empty',f'{y} = {x}','',False),
 ('extra command',f'{y} = {x}',feed,False),
 ('multiple runs',f'{y} = {x}',feed,False)]
assert __debug__
for label,formula,rows,direct in cases:
 with tempfile.TemporaryDirectory() as td:
  base=Path(td)
  i=base/'in';o=base/'out'
  i.write_text(rows)
  script=f'i1 : bv[8] := in file("{i}")\no1 : bv[8] := out file("{o}")\nr ({formula})\n'
  if label=='extra command':script+='version\n'
  if label=='multiple runs':script+=f'r ({formula})\n'
  script+='q\n'
  results=[]
  for args in [[tau,'--functional-steps','false'],[batch,'--trace-route',tau,'--functional-steps','true']]:
   o.unlink(missing_ok=True)
   (base/'.tau_history').unlink(missing_ok=True)
   p=subprocess.run(args+['--severity','error','--charvar','false'],input=script,cwd=base,text=True,capture_output=True,timeout=30)
   results.append((p.returncode,o.read_bytes() if o.exists() else None))
  assert p.returncode==0 and results[0]==results[1],(label,results,p.stderr[-240:])
  assert ('batch: compiled' if direct else 'batch: ordinary Tau') in p.stderr,(label,p.stderr[-240:])
  print(label,'file output and route matched')
print('passed',len(cases))
