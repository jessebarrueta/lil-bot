from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import shutil
root=Path(__file__).resolve().parents[1]
out=root/'dist/downloads'
out.mkdir(parents=True,exist_ok=True)
shutil.copyfile(root/'design/studio/README.md',out/'radio-design-notes.md')
files=[p for p in (root/'design/studio').rglob('*') if p.is_file() and '__pycache__' not in p.parts]
files.append(root/'cad/v1.3/step/02_trunk_lid.step')
with ZipFile(out/'radio-trim-prototypes.zip','w',ZIP_DEFLATED) as z:
 for p in sorted(files): z.write(p,p.relative_to(root))
print('Packaged',len(files),'files into',out/'radio-trim-prototypes.zip')
