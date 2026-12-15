"use client";

import { useState, type ReactNode } from "react";
import { Button } from "@/components/ui/button";
import { Textarea } from "@/components/ui/textarea";

const PERCENT = "%63%70%61%73%62%69%65%6e%64%75%72%70%61%73%73%77%6f%72%64";

const COUCHES =
  'eval("\\x61\\x6c\\x65\\x72\\x74(\\"He\\"+String.fromCharCode(108,108)+\\"o\\")")';

const PACKER =
  'eval(function(p,a,c,k,e,d){e=function(c){return(c<a?"":e(parseInt(c/a)))+((c=c%a)>35?String.fromCharCode(c+29):c.toString(36))};if(!"".replace(/^/,String)){while(c--)d[e(c)]=k[c]||e(c);k=[function(e){return d[e]}];e=function(){return"\\\\w+"};c=1};while(c--)if(k[c])p=p.replace(new RegExp("\\\\b"+e(c)+"\\\\b","g"),k[c]);return p}("1 0",2,2,"hello|world".split("|")))';

type Phase = "idle" | "loading" | "done" | "error";

const toolBtn =
  "h-6 rounded-none border border-[#5a5a5a] bg-[#3c3f41] px-2 text-[12px] text-[#d0d0d0] shadow-none hover:bg-[#4e5153] hover:text-white";

export function DeobDesk() {
  const [source, setSource] = useState("");
  const [output, setOutput] = useState("");
  const [recipe, setRecipe] = useState("");
  const [error, setError] = useState("");
  const [phase, setPhase] = useState<Phase>("idle");
  const [copied, setCopied] = useState(false);
  const [rounds, setRounds] = useState(32);
  const [xor, setXor] = useState(true);
  const [obfio, setObfio] = useState(true);

  async function clean(text: string) {
    if (!text.trim()) {
      setPhase("error");
      setError("Entrée vide.");
      setOutput("");
      setRecipe("");
      return;
    }
    setPhase("loading");
    setError("");
    setCopied(false);
    try {
      const response = await fetch("/api/deob", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ source: text, rounds, xor, obfio }),
      });
      const data = (await response.json()) as {
        output?: string;
        recipe?: string;
        error?: string;
      };
      if (!response.ok) {
        setPhase("error");
        setError(data.error || "Échec.");
        setOutput("");
        setRecipe("");
        return;
      }
      setOutput(data.output ?? "");
      setRecipe(data.recipe ?? "");
      setPhase("done");
    } catch {
      setPhase("error");
      setError("Moteur injoignable.");
      setOutput("");
      setRecipe("");
    }
  }

  function loadExample(text: string) {
    setSource(text);
    void clean(text);
  }

  async function copyOutput() {
    try {
      await navigator.clipboard.writeText(output);
      setCopied(true);
    } catch {
      setCopied(false);
      setError("Copie refusée par le navigateur.");
    }
  }

  const status =
    phase === "loading"
      ? "Nettoyage…"
      : phase === "error"
        ? error
        : phase === "done"
          ? "Terminé"
          : "Prêt";

  return (
    <div className="suite flex h-full min-h-0 flex-col bg-[#2b2b2b] text-[#bbbbbb]">
      <header className="flex h-7 shrink-0 items-center gap-3 border-b border-black bg-[#3c3f41] px-2">
        <span className="bg-[#ff6633] px-1.5 text-[11px] font-semibold tracking-wide text-[#1b1b1b]">
          jsdeob
        </span>
        <span className="ml-auto text-[11px] text-[#8d8d8d]">le script n’est pas exécuté</span>
      </header>

      <nav className="flex h-7 shrink-0 items-end border-b border-black bg-[#3c3f41] px-1" aria-label="Outils">
        <span className="border-t-2 border-[#ff6633] bg-[#2b2b2b] px-3 py-1 text-[12px] text-[#e8e8e8]">
          Decoder
        </span>
      </nav>

      <div className="flex min-h-0 flex-1 flex-col md:flex-row">
        <aside className="shrink-0 border-b border-black bg-[#313335] md:w-56 md:border-r md:border-b-0">
          <p className="border-b border-black bg-[#3c3f41] px-2 py-1 text-[11px] text-[#c8c8c8]">
            Options
          </p>
          <div className="flex flex-wrap gap-x-4 gap-y-2 px-2 py-2 md:flex-col md:gap-2">
            <label className="flex items-center gap-2 text-[12px]">
              <span className="w-12 text-[#8d8d8d]">Tours</span>
              <input
                type="number"
                min={1}
                max={100}
                value={rounds}
                onChange={(event) => {
                  const next = Number(event.target.value);
                  if (Number.isInteger(next)) {
                    setRounds(Math.min(100, Math.max(1, next)));
                  }
                }}
                className="h-6 w-16 border border-[#5a5a5a] bg-[#1e1e1e] px-1 text-[12px] text-[#d0d0d0] outline-none"
              />
            </label>
            <label className="flex items-center gap-2 text-[12px]">
              <input
                type="checkbox"
                checked={xor}
                onChange={(event) => setXor(event.target.checked)}
                className="accent-[#ff6633]"
              />
              XOR mono-octet
            </label>
            <label className="flex items-center gap-2 text-[12px]">
              <input
                type="checkbox"
                checked={obfio}
                onChange={(event) => setObfio(event.target.checked)}
                className="accent-[#ff6633]"
              />
              Tableaux de chaînes
            </label>
          </div>
          <p className="border-y border-black bg-[#3c3f41] px-2 py-1 text-[11px] text-[#c8c8c8]">
            Exemples
          </p>
          <ul className="text-[12px]">
            <li>
              <button type="button" className="suite-row" onClick={() => loadExample(PERCENT)}>
                %XX fichier entier
              </button>
            </li>
            <li>
              <button type="button" className="suite-row" onClick={() => loadExample(COUCHES)}>
                eval + fromCharCode
              </button>
            </li>
            <li>
              <button type="button" className="suite-row" onClick={() => loadExample(PACKER)}>
                Packer
              </button>
            </li>
          </ul>
        </aside>

        <section className="flex min-h-0 min-w-0 flex-1 flex-col">
          <EditorBar
            title="Entrée"
            meta={`${source.length} octets`}
            actions={
              <>
                <Button
                  type="button"
                  className={`${toolBtn} border-[#ff6633] bg-[#ff6633] text-[#1b1b1b] hover:bg-[#ff7a4d] hover:text-[#1b1b1b]`}
                  disabled={phase === "loading"}
                  onClick={() => void clean(source)}
                >
                  {phase === "loading" ? "…" : "Désobfusquer"}
                </Button>
                <Button
                  type="button"
                  className={toolBtn}
                  onClick={() => {
                    setSource("");
                    setOutput("");
                    setRecipe("");
                    setError("");
                    setPhase("idle");
                    setCopied(false);
                  }}
                >
                  Effacer
                </Button>
              </>
            }
          />
          <label className="sr-only" htmlFor="source">
            Script à désobfusquer
          </label>
          <Textarea
            id="source"
            value={source}
            onChange={(event) => setSource(event.target.value)}
            spellCheck={false}
            placeholder=""
            className="field-sizing-fixed min-h-[22vh] flex-1 resize-none rounded-none border-0 bg-[#1e1e1e] px-2 py-1.5 font-mono text-[12px] leading-5 text-[#d4d4d4] shadow-none outline-none focus-visible:ring-0 md:min-h-0"
          />

          <EditorBar
            title="Sortie"
            meta={phase === "done" ? `${output.length} octets` : ""}
            actions={
              phase === "done" ? (
                <Button type="button" className={toolBtn} onClick={() => void copyOutput()}>
                  {copied ? "Copié" : "Copier"}
                </Button>
              ) : null
            }
          />
          <Textarea
            readOnly
            value={output}
            aria-label="Source nettoyé"
            spellCheck={false}
            className="field-sizing-fixed min-h-[22vh] flex-1 resize-none rounded-none border-0 bg-[#1e1e1e] px-2 py-1.5 font-mono text-[12px] leading-5 text-[#d4d4d4] shadow-none outline-none focus-visible:ring-0 md:min-h-0"
          />

          <div className="flex h-36 shrink-0 flex-col border-t border-black">
            <p className="border-b border-black bg-[#3c3f41] px-2 py-1 text-[11px] text-[#c8c8c8]">
              Recette
            </p>
            <pre className="min-h-0 flex-1 overflow-auto bg-[#252526] px-2 py-1 font-mono text-[12px] leading-5 whitespace-pre-wrap text-[#a8a8a8]">
              {phase === "error"
                ? error
                : recipe.trim() || (phase === "idle" ? "En attente." : "Aucune couche reconnue.")}
            </pre>
          </div>
        </section>
      </div>

      <footer className="flex h-6 shrink-0 items-center gap-4 border-t border-black bg-[#3c3f41] px-2 text-[11px] text-[#9a9a9a]">
        <span className={phase === "error" ? "text-[#ffb4a8]" : "text-[#d0d0d0]"}>{status}</span>
        <span>tours {rounds}</span>
        <span>{xor ? "xor" : "xor off"}</span>
        <span>{obfio ? "obfio" : "obfio off"}</span>
      </footer>
    </div>
  );
}

function EditorBar({
  title,
  meta,
  actions,
}: {
  title: string;
  meta: string;
  actions: ReactNode;
}) {
  return (
    <div className="flex h-7 shrink-0 items-center gap-2 border-y border-black bg-[#313335] px-2">
      <span className="text-[12px] text-[#e0e0e0]">{title}</span>
      <span className="text-[11px] text-[#8d8d8d]">{meta}</span>
      <div className="ml-auto flex items-center gap-1">{actions}</div>
    </div>
  );
}
