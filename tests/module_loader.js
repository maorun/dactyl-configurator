// Test-Lader für die ES-Module der Web-App (js/*.js, app.js).
// Die Tests führen Teile der Module mit vm.runInContext in einem Sandbox-Kontext aus. Ein vm-Skript kennt weder
// import noch export; toScript entfernt beide und lässt den Rest des Codes unverändert. Die exportierten Namen
// (export const/let wird zu var) liegen dann im Kontext, wie vor der Umstellung im globalen Scope.
// Der Namensraum Dactyl (js/dactyl.js) entsteht aus den Exporten der Seitenmodule.
"use strict";

// Seitenmodule: wie vor der Umstellung je eine IIFE, die nur den Namensraum Dactyl (und DACTYL_MATRIX_CONSTANTS) freigibt.
// So kollidieren ihre internen Namen nicht mit Deklarationen eines Tests.
const SIDE_FILES = ["js/matrix-constants.js", "js/side-profiles.js", "js/side-right.js", "js/side-left.js", "js/side-state.js", "js/side-routing.js"];
const SIDE_IMPORT_SOURCES = /^\.\/(matrix-constants|side-profiles|side-state|side-routing|dactyl)\.js$/;
// Die Seitenmodule exportieren isPhysicalKey und isWiredSwitch unter anderem Namen (js/dactyl.js)
const SIDE_ALIASES = { sideHasPhysicalKey: "isPhysicalKey", sideHasWiredSwitch: "isWiredSwitch" };

function exportedNames(src) {
  const names = [];
  for (const m of src.matchAll(/^export (?:async )?(?:function\*?|class|const|let|var) ([A-Za-z_$][\w$]*)/gm)) names.push(m[1]);
  for (const m of src.matchAll(/^export \{([^}]*)\}/gm)) {
    for (const part of m[1].split(",")) {
      const name = part.trim().split(/\s+as\s+/)[0];
      if (name) names.push(name);
    }
  }
  return names;
}

// "import { a, b as c } from "./x.js";" aus einem Seitenmodul wird zu "var { a, b: c } = Dactyl;"
function importsFromSideModules(src) {
  const lines = [];
  const rest = src.replace(/^import (\{[^}]*\}) from "([^"]+)";[ \t]*\n/gm, (all, list, from) => {
    if (SIDE_IMPORT_SOURCES.test(from)) lines.push(`var ${list.replace(/\s+as\s+/g, ": ")} = Dactyl;`);
    return "";
  });
  return { rest, lines };
}

function stripModuleSyntax(src) {
  return src
    .replace(/^import [^;]*;[ \t]*\n/gm, "")
    .replace(/^export \* from [^;]*;[ \t]*\n/gm, "")
    .replace(/^export \{[^}]*\};?[ \t]*\n/gm, "")
    .replace(/^export (async function|function|class)\b/gm, "$1")
    .replace(/^export (const|let)\b/gm, "var");
}

function toScript(src, file) {
  const { rest, lines } = importsFromSideModules(src);
  if (SIDE_FILES.includes(file)) {
    const names = exportedNames(src).concat(file === "js/side-profiles.js" ? Object.keys(SIDE_ALIASES) : []);
    const entries = names.map(n => (SIDE_ALIASES[n] ? `${SIDE_ALIASES[n]}: ${n}, ${n}` : n)).join(", ");
    const matrixGlobal = file === "js/matrix-constants.js" ? "\n  globalThis.DACTYL_MATRIX_CONSTANTS = DACTYL_MATRIX_CONSTANTS;" : "";
    return `var Dactyl = typeof Dactyl === "undefined" ? {} : Dactyl;\n(function () {\n${lines.join("\n")}\n${stripModuleSyntax(rest)}\n  Object.assign(Dactyl, { ${entries} });${matrixGlobal}\n})();\n`;
  }
  return `${lines.join("\n")}\n${stripModuleSyntax(rest)}`;
}

// Quelltext eines Moduls als vm-Skript; andere Dateien (HTML, Firmware, Python) bleiben unverändert
function readModule(file, readRaw) {
  const src = readRaw(file);
  return /^(js\/[^/]+\.js|app\.js)$/.test(file) ? toScript(src, file) : src;
}

// Setter für geteilten Zustand ("export function setX(value) { x = value; }" in js/*.js). Im Browser schreibt nur das
// besitzende Modul die Variable; in einer Sandbox liegt der Zustand im Kontext, also definiert der Lader die Setter dort.
function stateSetterSource(readRaw) {
  const fs = require("fs");
  const path = require("path");
  const dir = path.join(__dirname, "..", "js");
  const defs = [];
  for (const file of fs.readdirSync(dir).filter(f => f.endsWith(".js"))) {
    const text = readRaw("js/" + file);
    for (const m of text.matchAll(/^export function (set[A-Z]\w*)\(value\) \{\n  (\w+) = value;\n\}/gm)) {
      defs.push(`function ${m[1]}(value) { ${m[2]} = value; }`);
    }
  }
  return defs.join("\n") + "\n";
}

// Stellt jedem vm-Skript die Setter voran; ein Test, der selbst eine gleichnamige Funktion definiert, überschreibt sie
function installSetters(vm, readRaw) {
  const preamble = stateSetterSource(readRaw);
  const original = vm.runInContext;
  vm.runInContext = function (code, ...rest) {
    return original.call(this, typeof code === "string" ? preamble + code : code, ...rest);
  };
}

// Alle Module, die app.js über import erreicht (Dateipfade wie "js/editor.js"). Ersetzt die Prüfung der <script>-Reihenfolge.
function reachableModules(readRaw) {
  const seen = new Set();
  const visit = file => {
    if (seen.has(file)) return;
    seen.add(file);
    const dir = file.includes("/") ? file.slice(0, file.lastIndexOf("/")) : "";
    for (const m of readRaw(file).matchAll(/^(?:import|export)\b[^;]*?\bfrom "(\.[^"]+)"|^import "(\.[^"]+)"/gm)) {
      const target = m[1] || m[2];
      const parts = (dir ? dir + "/" + target : target).split("/");
      const out = [];
      for (const part of parts) {
        if (part === "." || part === "") continue;
        if (part === "..") out.pop();
        else out.push(part);
      }
      visit(out.join("/"));
    }
  };
  visit("app.js");
  return seen;
}

// Ersetzt Kommentare durch Leerzeichen, den Inhalt von Strings und Regex-Literalen durch "_" (gleiche Länge, Zeilen bleiben
// erhalten). Ein "//" in einem String beginnt so keinen Kommentar, ein Anführungszeichen in einem Regex-Literal keinen String,
// und Text in einem String zählt nicht als Code. Template-Strings: Der Text bleibt "_", der Code in ${...} bleibt sichtbar
// (auch verschachtelt).
function stripComments(src) {
  const blank = text => text.replace(/[^\n]/g, "_");
  const out = [];
  // Ein Regex-Literal darf nur dort beginnen, wo ein Ausdruck anfängt: nach einem Operator, einer Klammer oder am Anfang.
  const regexAllowed = () => {
    const tail = out.join("").replace(/\s+$/, "");
    if (tail === "") return true;
    const last = tail[tail.length - 1];
    if (/[(,=:[!&|?{};+\-*%<>~^]/.test(last)) return true;
    return /(?:^|[^\w$.])(?:return|typeof|case|in|of|delete|void|throw|new|else|do)$/.test(tail);
  };
  // stack: "code" bei der obersten Ebene; ein Eintrag je offenem ${ ... } eines Template-Strings (Zähler der { }).
  const braces = [];
  let i = 0;
  const readTemplateText = () => {
    // liest ab dem Zeichen nach ` oder } bis zum nächsten ${ oder schließenden `
    let j = i;
    let text = "";
    while (j < src.length) {
      if (src[j] === "\\") { text += blank(src.slice(j, j + 2)); j += 2; continue; }
      if (src[j] === "`") { out.push(blank(text) + "`"); i = j + 1; return "end"; }
      if (src[j] === "$" && src[j + 1] === "{") { out.push(blank(text) + "${"); i = j + 2; return "expr"; }
      text += src[j];
      j++;
    }
    out.push(blank(text));
    i = j;
    return "end";
  };
  while (i < src.length) {
    const c = src[i], n = src[i + 1];
    if (c === "/" && n === "/") {
      const end = src.indexOf("\n", i);
      const stop = end === -1 ? src.length : end;
      out.push(src.slice(i, stop).replace(/[^\n]/g, " "));
      i = stop;
    } else if (c === "/" && n === "*") {
      const end = src.indexOf("*/", i + 2);
      const stop = end === -1 ? src.length : end + 2;
      out.push(src.slice(i, stop).replace(/[^\n]/g, " "));
      i = stop;
    } else if (c === '"' || c === "'") {
      let j = i + 1;
      while (j < src.length && src[j] !== c && src[j] !== "\n") j += src[j] === "\\" ? 2 : 1;
      out.push(c + blank(src.slice(i + 1, j)) + c);
      i = j + 1;
    } else if (c === "`") {
      out.push("`");
      i++;
      if (readTemplateText() === "expr") braces.push(0);
    } else if (c === "{" && braces.length) {
      braces[braces.length - 1]++;
      out.push(c);
      i++;
    } else if (c === "}" && braces.length) {
      if (braces[braces.length - 1] === 0) {
        braces.pop();
        out.push("}");
        i++;
        if (readTemplateText() === "expr") braces.push(0);
      } else {
        braces[braces.length - 1]--;
        out.push(c);
        i++;
      }
    } else if (c === "/" && regexAllowed()) {
      let j = i + 1;
      let inClass = false;
      while (j < src.length && src[j] !== "\n") {
        if (src[j] === "\\") { j += 2; continue; }
        if (src[j] === "[") inClass = true;
        else if (src[j] === "]") inClass = false;
        else if (src[j] === "/" && !inClass) break;
        j++;
      }
      if (src[j] === "/") {
        out.push("/" + blank(src.slice(i + 1, j)) + "/");
        i = j + 1;
      } else {
        out.push(c);
        i++;
      }
    } else {
      out.push(c);
      i++;
    }
  }
  return out.join("");
}

// Schreibzugriffe auf window oder globalThis in einem Modul. Gibt je Fund "Datei:Zeile: Text" zurück.
// Erkannt: Zuweisung und zusammengesetzte Zuweisung (auch mehrzeilig), ++/--, Object.assign/defineProperty/defineProperties/
// setPrototypeOf, Reflect.set/defineProperty/deleteProperty, delete, und ein Alias (const w = window; w.x = 1 wäre sonst
// unsichtbar). Lesen (window.addEventListener, window.print, window.open) ist erlaubt.
function globalWrites(file, src) {
  const target = "(?:window|globalThis|self)";
  const member = "(?:\\s*\\.\\s*[A-Za-z_$][\\w$]*|\\s*\\[[^\\]]*\\])";
  const patterns = [
    new RegExp(`\\b${target}${member}+\\s*(?:=(?!=)|\\+=|-=|\\*=|/=|%=|\\|\\|=|&&=|\\?\\?=|\\|=|&=|\\^=|<<=|>>>?=)`, "g"),
    new RegExp(`(?:\\+\\+|--)\\s*${target}${member}+|\\b${target}${member}+\\s*(?:\\+\\+|--)`, "g"),
    new RegExp(`\\bObject\\s*\\.\\s*(?:assign|defineProperty|defineProperties|setPrototypeOf)\\s*\\(\\s*${target}\\b`, "g"),
    new RegExp(`\\bReflect\\s*\\.\\s*(?:set|defineProperty|deleteProperty|setPrototypeOf)\\s*\\(\\s*${target}\\b`, "g"),
    new RegExp(`\\bdelete\\s+${target}\\b`, "g"),
    // Alias oder Zuweisung des Objekts selbst: "const w = window", "x = globalThis", "{ a } = window" bleiben melden, damit
    // ein Schreibzugriff über den Alias nicht unbemerkt bleibt; "window = x" überschreibt den Namen im Modul nicht, meldet aber ebenfalls
    new RegExp(`(?:\\b(?:const|let|var)\\s+[A-Za-z_$][\\w$]*|[A-Za-z_$][\\w$.]*|\\})\\s*=(?!=)\\s*${target}\\s*(?:[;,)\\n]|$)`, "g"),
    // Das Objekt selbst als Argument ("helper(window)") gibt ein Schreibrecht weiter; erlaubt sind nur die Lesefunktionen
    new RegExp(`\\b(?!(?:typeof|in|instanceof|of)\\b)[A-Za-z_$][\\w$.]*\\(\\s*(?:[^()]*,\\s*)?${target}\\s*[,)]`, "g"),
    new RegExp(`(?<!(?:const|let|var)\\s)\\b${target}\\s*=(?!=)`, "g")
  ];
  const text = stripComments(src);
  const lineOf = pos => text.slice(0, pos).split("\n").length;
  const lines = src.split("\n");
  const hits = new Map();
  for (const pattern of patterns) {
    for (const m of text.matchAll(pattern)) {
      const line = lineOf(m.index);
      hits.set(line, `${file}:${line}: ${lines[line - 1].trim()}`);
    }
  }
  return [...hits.entries()].sort((x, y) => x[0] - y[0]).map(([, v]) => v);
}

module.exports = { globalWrites, toScript, readModule, exportedNames, installSetters, reachableModules };
