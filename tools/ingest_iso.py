#!/usr/bin/env python3
"""Identify a PlayStation 2 disc image and write an identity manifest.

Reads the ISO 9660 primary volume descriptor, finds SYSTEM.CNF in the root
directory, extracts the boot executable, version and video mode, and hashes
the image in a single pass.
"""

import argparse
import datetime
import hashlib
import json
import os
import struct
import sys
import zlib

SECTOR = 2048
PVD_LBA = 16
PVD_TYPE = 1
PVD_MAGIC = b"CD001"


def fail(message):
    sys.exit(f"ingest_iso: {message}")


def read_at(fp, offset, size):
    fp.seek(offset)
    data = fp.read(size)
    if len(data) != size:
        fail(f"leitura curta em {offset:#x}: {len(data)} de {size}")
    return data


def both32(data, off):
    le = struct.unpack_from("<I", data, off)[0]
    be = struct.unpack_from(">I", data, off + 4)[0]
    if le != be:
        fail(f"campo both-endian inconsistente em {off}: {le} != {be}")
    return le


def read_pvd(fp):
    pvd = read_at(fp, PVD_LBA * SECTOR, SECTOR)
    if pvd[0] != PVD_TYPE or pvd[1:6] != PVD_MAGIC:
        fail("não é ISO 9660 com setores de 2048 bytes (PVD ausente)")
    volume_id = pvd[40:72].decode("ascii", "replace").strip()
    root = pvd[156:156 + 34]
    if root[0] != 34:
        fail("registro de diretório raiz inválido")
    root_lba = both32(root, 2)
    root_size = both32(root, 10)
    return volume_id, root_lba, root_size


def iter_records(data):
    pos = 0
    while pos < len(data):
        length = data[pos]
        if length == 0:
            pos = (pos // SECTOR + 1) * SECTOR
            continue
        rec = data[pos:pos + length]
        name_len = rec[32]
        name = rec[33:33 + name_len]
        if name not in (b"\x00", b"\x01"):
            yield {
                "name": name.decode("ascii", "replace"),
                "lba": both32(rec, 2),
                "size": both32(rec, 10),
                "flags": rec[25],
            }
        pos += length


def find_file(fp, root_lba, root_size, wanted):
    data = read_at(fp, root_lba * SECTOR, root_size)
    for rec in iter_records(data):
        base = rec["name"].split(";")[0].upper()
        if base == wanted.upper():
            return rec
    return None


def parse_system_cnf(text):
    fields = {}
    for line in text.splitlines():
        line = line.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        key, value = line.split("=", 1)
        fields[key.strip().upper()] = value.strip()
    return fields


def region_of(serial, vmode):
    prefix = serial.split("_")[0].upper()
    if prefix in {"SCES", "SCEE", "SLES", "SLED", "SCED"}:
        return "PAL (Europe)"
    if prefix in {"SCPS", "SCEJ", "SLPS", "SLPM", "SLAJ", "SCCS"}:
        return "NTSC-J (Japan)"
    if prefix in {"SCKA", "SLKA"}:
        return "NTSC-K (Korea)"
    if prefix in {"SCAJ", "SLAJ"}:
        return "NTSC (Asia)"
    if prefix in {"SCUS", "SLUS"}:
        return "NTSC-U (North America)"
    return f"desconhecida ({vmode or 'sem VMODE'})"


def hash_image(path):
    crc = 0
    md5 = hashlib.md5()
    sha1 = hashlib.sha1()
    sha256 = hashlib.sha256()
    size = 0
    with open(path, "rb") as fp:
        for chunk in iter(lambda: fp.read(8 * 1024 * 1024), b""):
            size += len(chunk)
            crc = zlib.crc32(chunk, crc)
            md5.update(chunk)
            sha1.update(chunk)
            sha256.update(chunk)
    return size, {
        "crc32": f"{crc & 0xFFFFFFFF:08x}",
        "md5": md5.hexdigest(),
        "sha1": sha1.hexdigest(),
        "sha256": sha256.hexdigest(),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("iso", help="caminho da imagem de disco (.iso)")
    parser.add_argument("--out", help="manifesto JSON de saída (padrão: out/ingest/<serial>.json)")
    parser.add_argument("--no-hash", action="store_true", help="não calcular os hashes da imagem")
    args = parser.parse_args()

    if not os.path.isfile(args.iso):
        fail(f"arquivo não encontrado: {args.iso}")

    with open(args.iso, "rb") as fp:
        volume_id, root_lba, root_size = read_pvd(fp)
        rec = find_file(fp, root_lba, root_size, "SYSTEM.CNF")
        if rec is None:
            fail("SYSTEM.CNF não encontrado na raiz do disco")
        cnf_raw = read_at(fp, rec["lba"] * SECTOR, rec["size"])

    cnf_text = cnf_raw.decode("ascii", "replace")
    fields = parse_system_cnf(cnf_text)
    boot = fields.get("BOOT2") or fields.get("BOOT") or ""
    executable = boot.split("\\")[-1].split(":")[-1].split(";")[0] if boot else ""
    serial = executable
    vmode = fields.get("VMODE", "")
    version = fields.get("VER", "")

    manifest = {
        "tool": "ingest_iso",
        "generated_at": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        "iso": os.path.abspath(args.iso),
        "volume_id": volume_id,
        "system_cnf": fields,
        "boot": boot,
        "executable": executable,
        "serial": serial,
        "version": version,
        "vmode": vmode,
        "region": region_of(serial, vmode),
    }
    if not args.no_hash:
        size, hashes = hash_image(args.iso)
        manifest["size"] = size
        manifest["hashes"] = hashes

    out = args.out or os.path.join(
        os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        "out", "ingest", f"{serial or 'unknown'}.json",
    )
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as fp:
        json.dump(manifest, fp, indent=2, ensure_ascii=False)
        fp.write("\n")

    print(f"serial:     {serial}")
    print(f"região:     {manifest['region']}  (VMODE={vmode or '-'})")
    print(f"versão:     {version or '-'}")
    print(f"executável: {executable or '-'}")
    print(f"volume:     {volume_id}")
    if not args.no_hash:
        print(f"tamanho:    {manifest['size']}")
        print(f"sha256:     {manifest['hashes']['sha256']}")
    print(f"manifesto:  {out}")


if __name__ == "__main__":
    main()
