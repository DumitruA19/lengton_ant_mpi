import express from "express";
import fs from "fs";
import path from "path";
import { spawn } from "child_process";
import crypto from "crypto";
import { fileURLToPath } from "url";

const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);
const rootDir = path.resolve(__dirname, "..");
const resultsDir = path.join(rootDir, "results");
const runsDir = path.join(resultsDir, "runs");
const app = express();
const port = Number(process.env.PORT || 3001);

const LIMITS = {
  n: { min: 1, max: 2000 },
  steps: { min: 1, max: 1000000 },
  ants: { min: 1, max: 5000 },
  processes: { min: 1, max: 8 },
  gatherEvery: { min: 0, max: 1000000 }
};

const sequentialBaselines = new Map();
const runIdPattern = /^[a-zA-Z0-9_-]+$/;
const framePattern = /^frame\.ppm_step_(\d{8})\.ppm$/;
const antFramePattern = /^frame_ants\.ppm_step_(\d{8})\.ppm$/;
const allowedRunFiles = new Set(["frame.ppm", "frame_ants.ppm"]);

app.use(express.json({ limit: "16kb" }));

function ensureResultsDir() {
  fs.mkdirSync(resultsDir, { recursive: true });
  fs.mkdirSync(runsDir, { recursive: true });
}

function parseInteger(value, name, limits) {
  if (!Number.isInteger(value)) {
    throw new Error(`${name} trebuie sa fie numar intreg.`);
  }
  if (value < limits.min || value > limits.max) {
    throw new Error(`${name} trebuie sa fie intre ${limits.min} si ${limits.max}.`);
  }
  return value;
}

function parseRequest(body) {
  const implementation = body?.implementation;
  if (implementation !== "seq" && implementation !== "mpi") {
    throw new Error("implementation trebuie sa fie seq sau mpi.");
  }

  const n = parseInteger(body?.n, "n", LIMITS.n);
  const steps = parseInteger(body?.steps, "steps", LIMITS.steps);
  const ants = parseInteger(body?.ants, "ants", LIMITS.ants);
  const gatherEvery = parseInteger(body?.gatherEvery ?? 0, "gatherEvery", LIMITS.gatherEvery);
  const processes = implementation === "mpi"
    ? parseInteger(body?.processes, "processes", LIMITS.processes)
    : 1;

  if (implementation === "mpi" && processes > n) {
    throw new Error("processes nu poate depasi N.");
  }

  return { implementation, n, steps, ants, processes, gatherEvery };
}

function buildRunConfig(input) {
  const runId = `${Date.now()}-${crypto.randomBytes(4).toString("hex")}`;
  const runDir = path.join(runsDir, runId);
  const outputFile = "frame.ppm";
  const outputPath = path.join(runDir, outputFile);
  const relativeOutput = path.posix.join("results", "runs", runId, outputFile);

  const simulationArgs = [
    `./langton_${input.implementation}`,
    "-n", String(input.n),
    "-t", String(input.steps),
    "-ants", String(input.ants),
    "-o", relativeOutput
  ];

  if (input.gatherEvery > 0) {
    simulationArgs.push("-gather", String(input.gatherEvery));
  }

  if (input.implementation === "seq") {
    return {
      runId,
      runDir,
      command: "./langton_seq",
      args: simulationArgs.slice(1),
      shellCommand: simulationArgs.join(" "),
      outputFile,
      outputPath
    };
  }

  const mpiArgs = [
    "--oversubscribe",
    "-np", String(input.processes),
    ...simulationArgs
  ];

  return {
    runId,
    runDir,
    command: "mpirun",
    args: mpiArgs,
    shellCommand: ["mpirun", ...mpiArgs].join(" "),
    outputFile,
    outputPath
  };
}

function extractMetric(regex, text, transform = (value) => value) {
  const match = text.match(regex);
  return match ? transform(match[1]) : null;
}

function validateRunId(runId) {
  if (!runIdPattern.test(runId)) {
    throw new Error("Run ID invalid.");
  }
  return runId;
}

function validateFrameFilename(filename) {
  if (allowedRunFiles.has(filename) || framePattern.test(filename) || antFramePattern.test(filename)) {
    return filename;
  }
  throw new Error("Fisier frame invalid.");
}

function createFrameEntry(runId, filename, step) {
  return {
    filename,
    step,
    url: `/api/runs/${encodeURIComponent(runId)}/frame/${encodeURIComponent(filename)}`
  };
}

function listRunFrames(runId) {
  const runDir = path.join(runsDir, validateRunId(runId));
  if (!fs.existsSync(runDir)) {
    throw new Error("Run-ul cerut nu exista.");
  }

  const files = fs.readdirSync(runDir);
  const frames = [];
  const antFrames = [];

  for (const file of files) {
    const frameMatch = file.match(framePattern);
    if (frameMatch) {
      frames.push(createFrameEntry(runId, file, Number(frameMatch[1])));
      continue;
    }

    const antMatch = file.match(antFramePattern);
    if (antMatch) {
      antFrames.push(createFrameEntry(runId, file, Number(antMatch[1])));
    }
  }

  frames.sort((left, right) => left.step - right.step);
  antFrames.sort((left, right) => left.step - right.step);

  const finalFrame = fs.existsSync(path.join(runDir, "frame.ppm"))
    ? createFrameEntry(runId, "frame.ppm", null)
    : null;
  const finalFrameWithAnts = fs.existsSync(path.join(runDir, "frame_ants.ppm"))
    ? createFrameEntry(runId, "frame_ants.ppm", null)
    : null;

  return {
    runId,
    frames,
    antFrames,
    finalFrame,
    finalFrameWithAnts,
    overlayAvailable: antFrames.length > 0 || Boolean(finalFrameWithAnts)
  };
}

function parseSimulationOutput(stdout, input, commandInfo) {
  const executionTime = extractMetric(/Timp executie=([0-9.]+)\s+secunde/, stdout, Number);
  const metrics = {
    version: extractMetric(/Versiune:\s*(.+)/, stdout),
    processes: extractMetric(/Procese=(\d+)/, stdout, Number) ?? input.processes,
    n: extractMetric(/N=(\d+)/, stdout, Number) ?? input.n,
    steps: extractMetric(/pasi=(\d+)/, stdout, Number) ?? input.steps,
    ants: extractMetric(/furnici=(\d+)/, stdout, Number) ?? input.ants,
    blackCells: extractMetric(/Celule negre=(\d+)/, stdout, Number),
    conflicts: extractMetric(/Conflicte rezolvate=(\d+)/, stdout, Number),
    migrations: extractMetric(/Migrari intre procese=(\d+)/, stdout, Number) ?? 0,
    executionTime,
    command: commandInfo.shellCommand
  };

  const baselineKey = `${metrics.n}:${metrics.steps}:${metrics.ants}`;
  if (input.implementation === "seq" && typeof executionTime === "number") {
    sequentialBaselines.set(baselineKey, executionTime);
  }

  const baseline = sequentialBaselines.get(baselineKey);
  if (input.implementation === "mpi" && baseline && executionTime) {
    metrics.speedup = Number((baseline / executionTime).toFixed(4));
    metrics.sequentialBaseline = baseline;
  }

  return metrics;
}

app.post("/api/run", (req, res) => {
  let input;
  try {
    input = parseRequest(req.body);
    ensureResultsDir();
  } catch (error) {
    return res.status(400).json({ error: error.message });
  }

  const runConfig = buildRunConfig(input);
  fs.mkdirSync(runConfig.runDir, { recursive: true });
  const child = spawn(runConfig.command, runConfig.args, {
    cwd: rootDir,
    stdio: ["ignore", "pipe", "pipe"]
  });

  let stdout = "";
  let stderr = "";
  let settled = false;

  child.stdout.on("data", (chunk) => {
    stdout += chunk.toString();
  });

  child.stderr.on("data", (chunk) => {
    stderr += chunk.toString();
  });

  child.on("error", (error) => {
    if (settled) {
      return;
    }
    settled = true;
    res.status(500).json({
      error: `Nu am putut porni comanda: ${error.message}`,
      command: runConfig.shellCommand
    });
  });

  child.on("close", (code) => {
    if (settled) {
      return;
    }
    settled = true;

    if (code !== 0) {
      return res.status(500).json({
        error: "Simularea a esuat.",
        exitCode: code,
        command: runConfig.shellCommand,
        stdout: stdout.trim(),
        stderr: stderr.trim()
      });
    }

    if (!fs.existsSync(runConfig.outputPath)) {
      return res.status(500).json({
        error: "Simularea s-a terminat, dar fisierul PPM lipseste.",
        command: runConfig.shellCommand,
        stdout: stdout.trim(),
        stderr: stderr.trim()
      });
    }

    const runFrames = listRunFrames(runConfig.runId);
    return res.json({
      runId: runConfig.runId,
      metrics: parseSimulationOutput(stdout, input, runConfig),
      frames: runFrames.frames,
      antFrames: runFrames.antFrames,
      finalFrame: runFrames.finalFrame,
      finalFrameWithAnts: runFrames.finalFrameWithAnts,
      overlayAvailable: runFrames.overlayAvailable
    });
  });
});

app.get("/api/runs/:runId/frames", (req, res) => {
  try {
    return res.json(listRunFrames(req.params.runId));
  } catch (error) {
    const status = error.message === "Run-ul cerut nu exista." ? 404 : 400;
    return res.status(status).json({ error: error.message });
  }
});

app.get("/api/runs/:runId/frame/:filename", (req, res) => {
  try {
    const runId = validateRunId(req.params.runId);
    const filename = validateFrameFilename(req.params.filename);
    const target = path.join(runsDir, runId, filename);

    if (!fs.existsSync(target)) {
      return res.status(404).json({ error: "Fisierul cerut nu exista." });
    }

    res.type("text/plain");
    return res.sendFile(target);
  } catch (error) {
    return res.status(400).json({ error: error.message });
  }
});

app.get("/api/ppm", (req, res) => {
  const file = typeof req.query.file === "string" ? path.basename(req.query.file) : "";
  if (!["ui_seq.ppm", "ui_mpi.ppm"].includes(file)) {
    return res.status(400).json({ error: "Fisier PPM invalid." });
  }

  const target = path.join(resultsDir, file);
  if (!fs.existsSync(target)) {
    return res.status(404).json({ error: "Fisierul cerut nu exista." });
  }

  res.type("text/plain");
  return res.sendFile(target);
});

app.listen(port, () => {
  ensureResultsDir();
  console.log(`Server pornit pe http://localhost:${port}`);
});
