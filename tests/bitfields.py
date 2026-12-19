"""Generate reproducible x86-64 bit-field layout probes for both compilers."""
import random

rng = random.Random(23)
checks = []
print("void emit_bytes(void *, long);")
for i in range(80):
    fields = ["unsigned char tag;"]
    for j in range(9):
        base, bits = rng.choice([("char", 8), ("short", 16), ("int", 32), ("long", 64)])
        if rng.randrange(5) == 0:
            fields.append(f"unsigned {base} :{rng.randint(0, bits)};")
        else:
            fields.append(f"unsigned {base} m{j}:{rng.randint(1, bits)};")
            checks.append(f"x{i}.m{j} = 1;")
    # Static zero-initialization makes unused bits observable on this target.
    print(f"struct S{i} {{ {' '.join(fields)} unsigned char tail; }} x{i};")
    checks.append(f"x{i}.tail = 255;")
    checks.append(f"emit_bytes(&x{i}, sizeof x{i});")
print("int main(void) {", *checks, "return 0; }", sep="\n")
