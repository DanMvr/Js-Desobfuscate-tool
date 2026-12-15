import { spawn } from "node:child_process";
import path from "node:path";

const MAX_INPUT = 512 * 1024;
const MAX_OUTPUT = 2 * 1024 * 1024;
const TIMEOUT_MS = 8000;

type EngineResult = {
  code: number | null;
  stdout: string;
  stderr: string;
  timedOut: boolean;
  tooLarge: boolean;
  missing: boolean;
};

function engineArgs(payload: object): string[] {
  const args: string[] = [];
  const raw = payload as { rounds?: unknown; xor?: unknown; obfio?: unknown };
  const rounds = raw.rounds;
  if (typeof rounds === "number" && Number.isInteger(rounds) && rounds >= 1 && rounds <= 100) {
    args.push("-r", String(rounds));
  }
  if (raw.xor === false) {
    args.push("--no-xor");
  }
  if (raw.obfio === false) {
    args.push("--no-obfio");
  }
  return args;
}

function runEngine(source: string, args: string[]): Promise<EngineResult> {
  const bin = path.join(process.cwd(), "bin", "jsdeob");
  return new Promise((resolve) => {
    const child = spawn(bin, args, { stdio: ["pipe", "pipe", "pipe"] });
    const out: Buffer[] = [];
    const err: Buffer[] = [];
    let outLen = 0;
    let errLen = 0;
    let tooLarge = false;
    let settled = false;

    const finish = (result: EngineResult) => {
      if (settled) {
        return;
      }
      settled = true;
      clearTimeout(timer);
      resolve(result);
    };

    const timer = setTimeout(() => {
      child.kill("SIGKILL");
      finish({
        code: null,
        stdout: "",
        stderr: "",
        timedOut: true,
        tooLarge: false,
        missing: false,
      });
    }, TIMEOUT_MS);

    child.stdout.on("data", (chunk: Buffer) => {
      outLen += chunk.length;
      if (outLen > MAX_OUTPUT) {
        tooLarge = true;
        child.kill("SIGKILL");
        return;
      }
      out.push(chunk);
    });
    child.stderr.on("data", (chunk: Buffer) => {
      errLen += chunk.length;
      if (errLen > 64 * 1024) {
        return;
      }
      err.push(chunk);
    });
    child.on("error", (error: NodeJS.ErrnoException) => {
      finish({
        code: null,
        stdout: "",
        stderr: "",
        timedOut: false,
        tooLarge: false,
        missing: error.code === "ENOENT",
      });
    });
    child.on("close", (code) => {
      finish({
        code,
        stdout: Buffer.concat(out).toString("utf8"),
        stderr: Buffer.concat(err).toString("utf8"),
        timedOut: false,
        tooLarge,
        missing: false,
      });
    });

    child.stdin.write(source);
    child.stdin.end();
  });
}

export async function POST(request: Request) {
  const site = request.headers.get("sec-fetch-site");
  if (site && site !== "same-origin" && site !== "none") {
    return Response.json({ error: "Requête refusée." }, { status: 403 });
  }

  let payload: unknown;
  try {
    payload = await request.json();
  } catch {
    return Response.json({ error: "Le corps de la requête n'est pas du JSON." }, { status: 400 });
  }

  const source =
    typeof payload === "object" && payload !== null && "source" in payload
      ? (payload as { source: unknown }).source
      : undefined;

  if (typeof source !== "string") {
    return Response.json({ error: "Collez le script à nettoyer." }, { status: 400 });
  }
  if (source.length === 0) {
    return Response.json({ error: "Le champ est vide." }, { status: 400 });
  }
  if (source.length > MAX_INPUT) {
    return Response.json({ error: "Le texte dépasse 512 Ko." }, { status: 413 });
  }

  const result = await runEngine(source, engineArgs(payload as object));
  if (result.missing) {
    return Response.json({ error: "Le moteur n'est pas disponible." }, { status: 500 });
  }
  if (result.timedOut) {
    return Response.json(
      { error: "Le nettoyage a pris trop de temps. Raccourcissez le script." },
      { status: 422 },
    );
  }
  if (result.tooLarge) {
    return Response.json({ error: "Le résultat dépasse 2 Mo." }, { status: 422 });
  }
  if (result.code !== 0) {
    const detail = result.stderr.trim().split("\n")[0] || "Le nettoyage a échoué.";
    return Response.json({ error: detail }, { status: 422 });
  }

  return Response.json({ output: result.stdout, recipe: result.stderr });
}
