"""Reuse the byte-checked JT082 generator for the owned startup caller."""
from pathlib import Path
from generate_projectile_tables import generate


def startup_motion():
    original = generate()
    return original.replace(
        "    func_seg7_0x001C(record.type);", "    motion_allocate(record.type);"
    ).replace(
        "        if(write.width==1) g_a5.write8_abs(address,(uint8_t)write.value);\n"
        "        else { g_a5.write8_abs(address,write.value>>8); g_a5.write8_abs(address+1,(uint8_t)write.value); }",
        "        this->write(address,write.value,write.width);",
    )


if __name__ == "__main__":
    target = Path(__file__).resolve().parents[1] / "src/startup_motion_tables.inc"
    target.write_bytes(startup_motion().encode("utf-8"))
    print(target)
