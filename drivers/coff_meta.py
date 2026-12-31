import struct
import sys

                                                                       
                                                                            
def sym_name(data, strtab, off):
    raw = data[off:off + 8]
    if raw[:4] == b"\0\0\0\0":
        idx = struct.unpack_from("<I", raw, 4)[0]
        end = strtab.find(b"\0", idx)
        return strtab[idx:end].decode(errors="ignore")
    return raw.split(b"\0")[0].decode(errors="ignore")


def main(src, dst_bin, dst_hdr):
    data = open(src, "rb").read()
    machine, nsec, _, ptr_sym, nsym, opt_size, _ = struct.unpack_from("<HHIIIHH", data, 0)
    if machine != 0x8664:
        raise SystemExit("not an amd64 COFF object")
    strtab_off = ptr_sym + nsym * 18
    strtab = data[strtab_off:]
    sec_off = 20 + opt_size
    target = None
    for i in range(nsec):
        off = sec_off + i * 40
        name = data[off:off + 8].split(b"\0")[0].decode(errors="ignore")
        vsize, vaddr, raw_size, raw_ptr = struct.unpack_from("<IIII", data, off + 8)
        chars = struct.unpack_from("<I", data, off + 36)[0]
        if (chars & 0x20000020) and name.startswith(".text"):
            target = (i + 1, raw_ptr, raw_size if raw_size else vsize)
            break
    if target is None:
        raise SystemExit("no exec .text section")
    sec_idx, raw_ptr, raw_size = target
    code = bytearray(data[raw_ptr:raw_ptr + raw_size])

    syms = {}
    for i in range(nsym):
        off = ptr_sym + i * 18
        name = sym_name(data, strtab, off)
        value, secnum = struct.unpack_from("<Ih", data, off + 8)
        if secnum == sec_idx and name:
            syms[name] = value

                                                                              
                                                                               
    for i in range(nsec):
        off = sec_off + i * 40
        name = data[off:off + 8].split(b"\0")[0].decode(errors="ignore")
        if not name.startswith(".text"):
            continue
        nrel, = struct.unpack_from("<H", data, off + 32)
        prel, = struct.unpack_from("<I", data, off + 24)
        for k in range(nrel):
            ro = prel + k * 10
            va, symidx, typ = struct.unpack_from("<IIH", data, ro)
            so = ptr_sym + symidx * 18
            sname = sym_name(data, strtab, so)
            sval, ssec = struct.unpack_from("<Ih", data, so + 8)
            if ssec != sec_idx:
                raise SystemExit("reloc %s in %s targets another section" % (sname, name))
            if typ == 4:                                                      
                disp = (sval - (va + 4)) & 0xFFFFFFFF
                struct.pack_into("<I", code, va, disp)
                print("reloc", hex(va), sname, "->", hex(sval), "disp", hex(disp))
            elif typ == 0:
                pass
            else:
                raise SystemExit("unsupported reloc type %d for %s" % (typ, sname))

    code = bytes(code)
    open(dst_bin, "wb").write(code)

    for i in range(nsym):
        off = ptr_sym + i * 18
        name = sym_name(data, strtab, off)
        value, secnum = struct.unpack_from("<Ih", data, off + 8)
        naux = data[off + 17]
        if secnum == sec_idx and name:
            syms[name] = value
    start = syms.get("sc_start", 0)
    leftovers = [k for k, v in syms.items() if not k.startswith(".") and v >= 0]
    hdr = []
    hdr.append("#pragma once\n")
    hdr.append("// Generated from drivers/build/sc.obj - do not edit by hand.\n")
    hdr.append("static constexpr unsigned RRS_SC_SIZE = %uu;\n" % raw_size)
    hdr.append("static constexpr unsigned RRS_SC_START = %uu;\n" % start)
    hdr.append("static constexpr unsigned RRS_SC_CFG = %uu;\n" % syms["sc_cfg"])
    open(dst_hdr, "w", encoding="utf-8").write("".join(hdr))
    print("sc.bin", raw_size, "start", start, "cfg", syms["sc_cfg"], "syms", sorted(leftovers))
    print(open(dst_hdr).read())


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
