import struct
import sys

                                                                          
                                              
def main(src, dst):
    data = open(src, "rb").read()
    machine, nsec, _, _, _, opt_size, _ = struct.unpack_from("<HHIIIHH", data, 0)
    if machine not in (0x8664,):
        raise SystemExit("not an amd64 COFF object")
    sec_off = 20 + opt_size
    best = None
    for i in range(nsec):
        off = sec_off + i * 40
        name = data[off:off + 8].split(b"\0")[0].decode(errors="ignore")
        vsize, vaddr, raw_size, raw_ptr = struct.unpack_from("<IIII", data, off + 8)
        chars = struct.unpack_from("<I", data, off + 36)[0]
        if chars & 0x20000020 and name.startswith(".text"):
            best = (raw_ptr, raw_size if raw_size else vsize)
            break
    if best is None:
        raise SystemExit("no .text section found")
    raw_ptr, size = best
    out = data[raw_ptr:raw_ptr + size]
    open(dst, "wb").write(out)
    print("extracted %s: %d bytes" % (dst, len(out)))

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
