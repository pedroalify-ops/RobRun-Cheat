import re
import sys

                                                                   
def main(bin_path, meta_path, out_path):
    sc = open(bin_path, "rb").read()
    meta = open(meta_path, "r", encoding="utf-8").read()
    size = int(re.search(r"RRS_SC_SIZE = (\d+)u", meta).group(1))
    cfg = int(re.search(r"RRS_SC_CFG = (\d+)u", meta).group(1))
    if size != len(sc):
        raise SystemExit("sc.bin size %d differs from sc_meta %d" % (len(sc), size))
    lines = [
        "#pragma once",
        "// Generated from drivers/build/sc.bin by drivers/gen_sc_header.py. Do not edit.",
        "static constexpr unsigned RRS_SC_SIZE = %du;" % size,
        "static constexpr unsigned RRS_SC_CFG = %du;" % cfg,
        "static constexpr unsigned char RRS_SC_BYTES[RRS_SC_SIZE] = {",
    ]
    for i in range(0, len(sc), 12):
        lines.append("    " + ", ".join("0x%02x" % b for b in sc[i:i + 12]) + ",")
    lines.append("};")
    open(out_path, "w", newline="\n").write("\n".join(lines) + "\n")
    print("wrote", out_path, "size", size, "cfg", cfg)

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
