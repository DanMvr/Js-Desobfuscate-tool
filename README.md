# JS Desobfuscate

Après un challenge Root-Me où il fallait désobfusquer du JavaScript, j’ai voulu comprendre comment ces couches s’enlèvent, plutôt que de coller le script dans un outil et d’attendre le résultat.

jsdeob est le programme que j’ai écrit pour ça. Il lit le texte, reconnaît la couche du dessus et la retire, puis recommence : échappements, `fromCharCode`, `atob`, packer Dean Edwards, tableaux de chaînes, XOR mono-octet, `eval` d’une chaîne. Le script n’est jamais exécuté.

![Bureau](docs/bureau.png)

## Page

```bash
npm install
npm run dev
```

La page s'ouvre sur le port 3847. C'est un bureau sombre : options à gauche, éditeur d'entrée, éditeur de sortie, journal de recette. **Désobfusquer** lance le nettoyage. Le script n'est pas exécuté : la page envoie le texte au binaire `bin/jsdeob`, compilé depuis `src/` au démarrage.

La recette s'affiche sur la sortie d'erreur. Le code nettoyé va sur la sortie standard, donc on peut le rediriger.

## Compiler

```bash
make
make test
```

Il faut un compilateur C11 (`cc` ou `clang`) et la bibliothèque mathématique.

## Utiliser

```bash
./jsdeob examples/couches.js
./jsdeob examples/packer.js > propre.js
./jsdeob --detect script.js
./jsdeob -o propre.js script.js
```

Sans nom de fichier, jsdeob lit l'entrée standard.

```bash
printf '%s' 'String.fromCharCode(72,101,108,108,111)' | ./jsdeob
```

### Options

| Option | Effet |
| --- | --- |
| `-o fichier` | Écrit le source nettoyé dans ce fichier |
| `-r N` | Nombre maximum de tours (défaut 32) |
| `-q` | N'affiche pas la recette |
| `--detect` | N'affiche que la recette |
| `--no-xor` | Ne tente pas le XOR mono-octet |
| `--no-obfio` | Ignore les tableaux style javascript-obfuscator |
| `--selftest` | Lance les tests internes |

## Ce qui est reconnu tout seul

- Échappements `\x`, `\u`, `\u{…}` et octaux, y compris dans les identifiants (`\u0065val`)
- `String.fromCharCode` / `fromCodePoint`, y compris `.apply`, `["fromCharCode"]` et `.map(...).join("")`
- Concaténation de littéraux et `["a","b"].join("")`
- `atob`, `decodeURIComponent`, `decodeURI`, `unescape`
- `"…".split("").reverse().join("")`
- Chaînes hexadécimales et entités HTML (`&#72;`, `&#x48;`)
- XOR mono-octet, si le texte qui en sort est nettement plus lisible
- Packer Dean Edwards (`eval(function(p,a,c,k,e,d){…})`)
- Tableau de chaînes style javascript-obfuscator : base64 de cet outil, RC4 si la clé est un littéral, rotation `push`/`shift` quand la somme `parseInt` est reconnaissable
- `eval("…")`, `(eval)("…")`, `(0,eval)("…")`, et `setTimeout` / `setInterval` d'une chaîne de code
- Fichier entier qui n'est qu'une chaîne, du Base64, du `%XX` ou de l'hexadécimal

JSFuck, JJEncode et AAEncode sont **signalés** dans la recette. Les décoder demande un interpréteur JavaScript ; jsdeob ne fait qu'analyser le texte, il n'exécute rien.

Le contrôle de flux aplati, les appels dont l'index n'est pas une constante, et les chaînes déchiffrées par une fonction qui n'a pas la forme habituelle restent en place. La recette le dit quand le motif javascript-obfuscator est visible mais pas assez régulier pour être résolu.
