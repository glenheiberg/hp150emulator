"""Copy verified source ROMs into this project's ignored originals directory."""
import argparse
import hashlib
from pathlib import Path
expected={
 'U65':'72c700aa2f99470fdb53711ce53689a0a49cd8473714250cb3f1da340adf0d7d',
 'U64':'23072cff33df233784505683f58db1101a69fcb8bf66baf45274c2b660372b2b',
 'U63':'9b6d8b26f91256f6c8a9bfb0673acae71e0a633470bc30189ff0a151b4b1e80e',
 'U62':'7ce3acfe6e44d05c4bfd2c1c423b9bd17ec5261318a94b8c2ad6bacdc89eb0a6',
 'U61':'22d88a044ba3f450f9d6706df33d9c4238e5488a5af339963559a05b75be9f2d',
 'U513':'d124fd33c85e64cd8e317b637d30ac503cb2103e61873bfff839e765a6800660'}
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--source',type=Path,default=Path(__file__).resolve().parents[1]/'originals/roms')
p.add_argument('--destination',type=Path,default=Path(__file__).resolve().parents[1]/'originals/roms')
a=p.parse_args();a.destination.mkdir(parents=True,exist_ok=True)
for socket,sha in expected.items():
    source=next(p for p in a.source.iterdir() if socket.lower() in p.name.lower());data=source.read_bytes()
    assert hashlib.sha256(data).hexdigest()==sha,source
    dest=a.destination/source.name.lower()
    if dest.exists():assert dest.read_bytes()==data, f'Existing destination differs: {dest}'
    else:dest.write_bytes(data)
    print(socket,sha)
