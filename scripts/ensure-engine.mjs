import { spawnSync } from "node:child_process";
import { chmodSync, existsSync, mkdirSync } from "node:fs";
import path from "node:path";

const root = process.cwd();
const out = path.join(root, "bin", "jsdeob");
const sources = [
  "buf.c",
  "codec.c",
  "scan.c",
  "passes.c",
  "deob.c",
  "selftest.c",
  "main.c",
].map((name) => path.join(root, "src", name));

mkdirSync(path.dirname(out), { recursive: true });

const compiled = spawnSync(
  "cc",
  ["-std=c11", "-O2", "-static", "-o", out, ...sources, "-lm"],
  { stdio: "inherit" },
);

if (compiled.status === 0) {
  chmodSync(out, 0o755);
  process.exit(0);
}

if (existsSync(out)) {
  process.stderr.write("cc indisponible : le binaire bin/jsdeob déjà présent est conservé.\n");
  process.exit(0);
}

process.stderr.write("Impossible de produire bin/jsdeob.\n");
process.exit(1);
