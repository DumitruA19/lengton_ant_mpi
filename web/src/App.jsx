import { useEffect, useRef, useState } from "react";

const defaults = {
  implementation: "seq",
  n: 300,
  steps: 5000,
  ants: 20,
  processes: 4,
  gatherEvery: 100
};

const limits = {
  n: { min: 1, max: 2000 },
  steps: { min: 1, max: 1000000 },
  ants: { min: 1, max: 5000 },
  processes: { min: 1, max: 8 },
  gatherEvery: { min: 0, max: 1000000 }
};

const fpsOptions = [2, 5, 10, 15, 30];

function parsePpm(text) {
  const tokens = text.replace(/#.*$/gm, "").trim().split(/\s+/);
  if (tokens[0] !== "P3") {
    throw new Error("Fisierul PPM nu este in format P3.");
  }

  const width = Number(tokens[1]);
  const height = Number(tokens[2]);
  const max = Number(tokens[3]);
  if (!width || !height || max !== 255) {
    throw new Error("Header PPM invalid.");
  }

  const pixels = new Uint8ClampedArray(width * height * 4);
  let pixelIndex = 0;

  for (let i = 4; i + 2 < tokens.length && pixelIndex < pixels.length; i += 3) {
    pixels[pixelIndex++] = Number(tokens[i]);
    pixels[pixelIndex++] = Number(tokens[i + 1]);
    pixels[pixelIndex++] = Number(tokens[i + 2]);
    pixels[pixelIndex++] = 255;
  }

  return { width, height, pixels };
}

function drawParsedFrame(canvas, parsed) {
  const context = canvas.getContext("2d");
  const imageData = context.createImageData(parsed.width, parsed.height);
  imageData.data.set(parsed.pixels);
  canvas.width = parsed.width;
  canvas.height = parsed.height;
  context.putImageData(imageData, 0, 0);
}

function FrameCanvas({ frame, title }) {
  const canvasRef = useRef(null);
  const [status, setStatus] = useState("Nicio imagine disponibila.");

  useEffect(() => {
    if (!frame?.url) {
      setStatus("Nicio imagine disponibila.");
      return;
    }

    let cancelled = false;

    async function loadFrame() {
      setStatus("Se incarca imaginea PPM...");
      const response = await fetch(frame.url);
      if (!response.ok) {
        throw new Error("Nu am putut citi fisierul PPM.");
      }

      const parsed = parsePpm(await response.text());
      if (cancelled) {
        return;
      }

      drawParsedFrame(canvasRef.current, parsed);
      setStatus(`${title}: ${parsed.width}x${parsed.height}`);
    }

    loadFrame().catch((error) => {
      if (!cancelled) {
        setStatus(error.message);
      }
    });

    return () => {
      cancelled = true;
    };
  }, [frame, title]);

  return (
    <section className="panel viewer">
      <div className="panel-header">
        <h2>Vizualizare finala</h2>
        <span>{status}</span>
      </div>
      <div className="canvas-wrap">
        <canvas ref={canvasRef} />
      </div>
    </section>
  );
}

function Metric({ label, value }) {
  return (
    <div className="metric">
      <span>{label}</span>
      <strong>{value ?? "-"}</strong>
    </div>
  );
}

function AnimationPlayer({ runData }) {
  const canvasRef = useRef(null);
  const cacheRef = useRef(new Map());
  const [showAnts, setShowAnts] = useState(true);
  const [fps, setFps] = useState(10);
  const [currentIndex, setCurrentIndex] = useState(0);
  const [isPlaying, setIsPlaying] = useState(false);
  const [status, setStatus] = useState("Alege o rulare cu frame-uri.");
  const [exporting, setExporting] = useState(false);

  const frames = showAnts && runData?.antFrames?.length ? runData.antFrames : runData?.frames ?? [];
  const overlayAvailable = Boolean(runData?.overlayAvailable);
  const currentFrame = frames[currentIndex] ?? null;

  useEffect(() => {
    setCurrentIndex(0);
    setIsPlaying(false);
    cacheRef.current.clear();
  }, [runData?.runId, showAnts]);

  async function loadParsedFrame(frame) {
    if (!frame?.url) {
      return null;
    }

    if (cacheRef.current.has(frame.url)) {
      return cacheRef.current.get(frame.url);
    }

    const response = await fetch(frame.url);
    if (!response.ok) {
      throw new Error("Nu am putut citi un frame PPM.");
    }

    const parsed = parsePpm(await response.text());
    cacheRef.current.set(frame.url, parsed);

    if (cacheRef.current.size > 12) {
      const oldestKey = cacheRef.current.keys().next().value;
      cacheRef.current.delete(oldestKey);
    }

    return parsed;
  }

  async function renderFrame(frame, canvas = canvasRef.current) {
    const parsed = await loadParsedFrame(frame);
    if (!parsed || !canvas) {
      return;
    }
    drawParsedFrame(canvas, parsed);
    setStatus(`${frame.filename} · step ${frame.step ?? "final"}`);
  }

  useEffect(() => {
    if (!currentFrame) {
      setStatus("Nu exista frame-uri pentru aceasta rulare. Foloseste imaginea finala.");
      return;
    }

    let cancelled = false;
    renderFrame(currentFrame).catch((error) => {
      if (!cancelled) {
        setStatus(error.message);
      }
    });

    return () => {
      cancelled = true;
    };
  }, [currentFrame]);

  useEffect(() => {
    if (!isPlaying || frames.length === 0) {
      return undefined;
    }

    const intervalId = window.setInterval(() => {
      setCurrentIndex((index) => (index + 1) % frames.length);
    }, 1000 / fps);

    return () => {
      window.clearInterval(intervalId);
    };
  }, [isPlaying, frames.length, fps]);

  async function exportVideo() {
    if (!frames.length || !canvasRef.current || exporting) {
      return;
    }

    setExporting(true);
    setIsPlaying(false);
    setStatus("Se exporta video WebM...");

    try {
      const canvas = canvasRef.current;
      const stream = canvas.captureStream(fps);
      const chunks = [];
      const recorder = new MediaRecorder(stream, { mimeType: "video/webm" });

      const recorderDone = new Promise((resolve) => {
        recorder.ondataavailable = (event) => {
          if (event.data.size > 0) {
            chunks.push(event.data);
          }
        };
        recorder.onstop = resolve;
      });

      recorder.start();

      for (let index = 0; index < frames.length; index += 1) {
        setCurrentIndex(index);
        await renderFrame(frames[index], canvas);
        await new Promise((resolve) => window.setTimeout(resolve, 1000 / fps));
      }

      recorder.stop();
      await recorderDone;

      const blob = new Blob(chunks, { type: "video/webm" });
      const objectUrl = URL.createObjectURL(blob);
      const link = document.createElement("a");
      link.href = objectUrl;
      link.download = `langton_ant_animation_${runData.runId}.webm`;
      link.click();
      URL.revokeObjectURL(objectUrl);
      setStatus("Export WebM finalizat.");
    } catch (error) {
      setStatus(error.message || "Exportul video a esuat.");
    } finally {
      setExporting(false);
    }
  }

  return (
    <section className="panel viewer">
      <div className="panel-header">
        <h2>Animație / Video</h2>
        <span>{status}</span>
      </div>

      <div className="toggle-row">
        <button className={!showAnts ? "ghost-button active" : "ghost-button"} type="button" onClick={() => setShowAnts(false)}>
          Afiseaza doar urmele
        </button>
        <button
          className={showAnts ? "ghost-button active" : "ghost-button"}
          type="button"
          onClick={() => setShowAnts(true)}
          disabled={!overlayAvailable}
        >
          Afiseaza furnicile
        </button>
      </div>

      <div className="canvas-wrap">
        <canvas ref={canvasRef} />
      </div>

      <div className="player-meta">
        <span>Frame curent: {frames.length ? currentIndex + 1 : 0} / {frames.length}</span>
        <span>Step curent: {currentFrame?.step ?? "-"}</span>
      </div>

      <div className="controls-grid">
        <button className="ghost-button" type="button" onClick={() => setIsPlaying(true)} disabled={!frames.length || exporting}>Play</button>
        <button className="ghost-button" type="button" onClick={() => setIsPlaying(false)} disabled={!frames.length}>Pause</button>
        <button className="ghost-button" type="button" onClick={() => { setIsPlaying(false); setCurrentIndex(0); }} disabled={!frames.length}>Restart</button>
        <button className="ghost-button" type="button" onClick={() => { setIsPlaying(false); setCurrentIndex((index) => Math.max(index - 1, 0)); }} disabled={!frames.length}>Previous frame</button>
        <button className="ghost-button" type="button" onClick={() => { setIsPlaying(false); setCurrentIndex((index) => Math.min(index + 1, frames.length - 1)); }} disabled={!frames.length}>Next frame</button>
        <button className="ghost-button export-button" type="button" onClick={exportVideo} disabled={!frames.length || exporting}>
          {exporting ? "Export..." : "Exporta video WebM"}
        </button>
      </div>

      <div className="slider-row">
        <input
          type="range"
          min="0"
          max={Math.max(frames.length - 1, 0)}
          value={Math.min(currentIndex, Math.max(frames.length - 1, 0))}
          onChange={(event) => {
            setIsPlaying(false);
            setCurrentIndex(Number(event.target.value));
          }}
          disabled={!frames.length}
        />

        <label className="fps-select">
          FPS
          <select value={fps} onChange={(event) => setFps(Number(event.target.value))}>
            {fpsOptions.map((option) => (
              <option key={option} value={option}>{option} FPS</option>
            ))}
          </select>
        </label>
      </div>
    </section>
  );
}

export default function App() {
  const [form, setForm] = useState(defaults);
  const [loading, setLoading] = useState(false);
  const [error, setError] = useState("");
  const [result, setResult] = useState(null);

  function updateField(event) {
    const { name, value } = event.target;
    setForm((current) => ({
      ...current,
      [name]: name === "implementation" ? value : Number(value)
    }));
  }

  async function handleSubmit(event) {
    event.preventDefault();
    setLoading(true);
    setError("");

    try {
      const response = await fetch("/api/run", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(form)
      });

      const payload = await response.json();
      if (!response.ok) {
        throw new Error(payload.error || "Rularea a esuat.");
      }

      setResult(payload);
    } catch (submitError) {
      setError(submitError.message);
      setResult(null);
    } finally {
      setLoading(false);
    }
  }

  const metrics = result?.metrics ?? null;
  const preferredFinalFrame = result?.finalFrameWithAnts || result?.finalFrame || null;
  const hasFrames = (result?.frames?.length ?? 0) > 0 || (result?.antFrames?.length ?? 0) > 0;

  return (
    <main className="page-shell">
      <section className="hero">
        <p className="eyebrow">Langton&apos;s Ant · C / MPI Runner</p>
        <h1>Simulare interactiva pentru varianta secventiala si MPI</h1>
        <p className="subtitle">
          Ruleaza benchmark-uri vizuale, vezi urmele sau furnicile si exporta animatia direct in WebM.
        </p>
      </section>

      <div className="layout">
        <section className="panel">
          <div className="panel-header">
            <h2>Configurare</h2>
            <span>Recomandat: N 300, 5000 pasi, 20 furnici, gather 100, 10 FPS</span>
          </div>

          <form className="form-grid" onSubmit={handleSubmit}>
            <label>
              Implementare
              <select name="implementation" value={form.implementation} onChange={updateField}>
                <option value="seq">Secventiala</option>
                <option value="mpi">MPI</option>
              </select>
            </label>

            <label>
              N
              <input name="n" type="number" min={limits.n.min} max={limits.n.max} value={form.n} onChange={updateField} />
            </label>

            <label>
              Pasi
              <input name="steps" type="number" min={limits.steps.min} max={limits.steps.max} value={form.steps} onChange={updateField} />
            </label>

            <label>
              Furnici
              <input name="ants" type="number" min={limits.ants.min} max={limits.ants.max} value={form.ants} onChange={updateField} />
            </label>

            <label>
              Procese
              <input
                name="processes"
                type="number"
                min={limits.processes.min}
                max={limits.processes.max}
                value={form.processes}
                onChange={updateField}
                disabled={form.implementation !== "mpi"}
              />
            </label>

            <label>
              Gather every
              <input
                name="gatherEvery"
                type="number"
                min={limits.gatherEvery.min}
                max={limits.gatherEvery.max}
                value={form.gatherEvery}
                onChange={updateField}
              />
            </label>

            <button className="run-button" type="submit" disabled={loading}>
              {loading ? "Rulez simularea..." : "Ruleaza simularea"}
            </button>
          </form>

          {error ? <p className="error-box">{error}</p> : null}
        </section>

        <section className="panel">
          <div className="panel-header">
            <h2>Rezultate</h2>
            <span>{metrics?.version || "Asteapta o rulare"}</span>
          </div>

          <div className="metrics-grid">
            <Metric label="Timp executie" value={metrics ? `${metrics.executionTime} s` : null} />
            <Metric label="Celule negre" value={metrics?.blackCells} />
            <Metric label="Conflicte" value={metrics?.conflicts} />
            <Metric label="Migrari" value={metrics?.migrations} />
            <Metric label="Procese" value={metrics?.processes} />
            <Metric label="Speedup" value={metrics?.speedup ?? "-"} />
          </div>

          <div className="result-card">
            <p><strong>Run ID:</strong> {result?.runId ?? "-"}</p>
            <p><strong>N:</strong> {metrics?.n ?? "-"}</p>
            <p><strong>Pasi:</strong> {metrics?.steps ?? "-"}</p>
            <p><strong>Furnici:</strong> {metrics?.ants ?? "-"}</p>
            <p><strong>Frame-uri:</strong> {(result?.frames?.length ?? 0) || (result?.antFrames?.length ?? 0) || 0}</p>
          </div>

          <div className="command-box">
            <span>Comanda rulata</span>
            <code>{metrics?.command || "./langton_seq ..."}</code>
          </div>
        </section>
      </div>

      {hasFrames ? <AnimationPlayer runData={result} /> : null}
      <FrameCanvas frame={preferredFinalFrame} title={preferredFinalFrame?.filename || "Output final"} />
    </main>
  );
}
