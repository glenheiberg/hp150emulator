"""Read and audit the HP-150 FAT12 volume without modifying it."""
import hashlib
import struct


class Volume:
    def __init__(self, data):
        self.data = data
        (self.bps, self.spc, self.reserved, self.fats, self.entries,
         self.total, self.media, self.spf) = struct.unpack_from('<HBHBHHBH', data, 11)
        assert self.bps == 256 and self.fats == 2
        self.fat = data[self.reserved*self.bps:(self.reserved+self.spf)*self.bps]
        self.root = (self.reserved+self.fats*self.spf)*self.bps
        self.start = self.root+self.entries*32
        self.cluster_bytes = self.bps*self.spc
        self.clusters = (self.total*self.bps-self.start)//self.cluster_bytes
        assert self.clusters < 4085
        assert self.fat == data[(self.reserved+self.spf)*self.bps:self.root]

    def next(self, c):
        value = int.from_bytes(self.fat[c*3//2:c*3//2+2], 'little')
        return value >> 4 if c & 1 else value & 4095

    def chain(self, c):
        chain = []
        while 2 <= c < self.clusters+2:
            assert c not in chain, f'FAT cycle at {c}'
            chain.append(c)
            c = self.next(c)
        if chain:
            assert c >= 0xff8, f'Invalid FAT termination: {c:03x}'
        return chain

    def contents(self, chain):
        return b''.join(self.data[self.start+(c-2)*self.cluster_bytes:
                                  self.start+(c-1)*self.cluster_bytes] for c in chain)

    def directory(self, data):
        for off in range(0, len(data), 32):
            e = data[off:off+32]
            if not e[0]:
                break
            if e[0] in (229, 46) or e[11] & 8:
                continue
            name = e[:8].decode('ascii').rstrip()
            extension = e[8:11].decode('ascii').rstrip()
            if extension:
                name += '.'+extension
            yield name, e[11], int.from_bytes(e[26:28], 'little'), int.from_bytes(e[28:32], 'little')

    def file(self, name):
        for path, attr, cluster, length in self.directory(self.data[self.root:self.start]):
            if path == name:
                return self.contents(self.chain(cluster))[:length]
        raise FileNotFoundError(name)

    def audit(self):
        owners, files, crosslinks, visited = {}, {}, [], set()
        def walk(data, prefix=''):
            for name, attr, c, size in self.directory(data):
                path = prefix+name
                chain = self.chain(c)
                for cluster in chain:
                    if cluster in owners:
                        crosslinks.append([cluster, owners[cluster], path])
                    owners[cluster] = path
                if attr & 16:
                    if c not in visited:
                        visited.add(c)
                        walk(self.contents(chain), path+'/')
                else:
                    assert size <= len(chain)*self.cluster_bytes, f'Short chain: {path}'
                    files[path] = dict(size=size, clusters=chain,
                                      sha256=hashlib.sha256(self.contents(chain)[:size]).hexdigest())
        walk(self.data[self.root:self.start])
        lost = [c for c in range(2, self.clusters+2)
                if self.next(c) not in (0, 0xff7) and c not in owners]
        return dict(totalClusters=self.clusters, clusterBytes=self.cluster_bytes,
                    freeClusters=sum(self.next(c)==0 for c in range(2, self.clusters+2)),
                    lostClusters=lost, crosslinks=crosslinks, files=files)
