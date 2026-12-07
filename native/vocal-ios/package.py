"""Build a portable, dependency-free Xcode kit with the project at its root."""
from pathlib import Path
import shutil
import sys

here = Path(__file__).resolve().parent
repo = here.parents[1]
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=False)
for path in list(here.glob('*.swift')) + [here/'Bridge.h', here/'Bridge.cpp', here/'README.md']:
    shutil.copy2(path, out)
shutil.copytree(here/'Assets.xcassets', out/'Assets.xcassets')
project = out/'Vocal.xcodeproj'/'project.pbxproj'
project.parent.mkdir()
contents = (here/'Vocal.xcodeproj'/'project.pbxproj').read_text()
for engine in ('amp-playground','vocal-playground'):
    shutil.copytree(repo/'native'/engine/'core', out/'Engine'/engine)
    contents = contents.replace('../'+engine+'/core', 'Engine/'+engine)
for asset in ('audio/the-first-part-dry-vocal.wav','images/the-first-part.jpg','audio/README.md'):
    src = repo/'dist/amps/vocals'/asset
    target = out/'Demo'/src.name
    target.parent.mkdir(exist_ok=True)
    shutil.copy2(src,target)
    contents = contents.replace('../../dist/amps/vocals/'+asset, 'Demo/'+src.name)
assert '../' not in contents
project.write_text(contents)
shutil.make_archive(str(out), 'zip', out.parent, out.name)
