"""Train & convert a streaming microWakeWord second-ear model (Way 3).

Usage:
  tools/venv/bin/python tools/train_ear.py OUT_DIR STEPS [--net NET_JSON] [--start WEIGHTS.h5] [--hard] [--with-mine half|all]
"""
import argparse, json, os, sys, time
import numpy as np

os.environ["TF_CPP_MIN_LOG_LEVEL"] = "3"
os.environ["OMP_NUM_THREADS"] = "4"

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FEAT = os.path.join(ROOT, "tools", "feat")
sys.path.insert(0, os.path.join(ROOT, "tools", "mww"))

import tensorflow as tf
tf.config.threading.set_intra_op_parallelism_threads(4)
tf.config.threading.set_inter_op_parallelism_threads(2)

from microwakeword import mixednet, utils
from microwakeword.layers import modes

def load_bank(name):
    x = np.memmap(os.path.join(FEAT, f"{name}.u16"), np.uint16, "r").reshape(-1, 40)
    n = np.load(os.path.join(FEAT, f"{name}_n.npy"))
    lab = json.load(open(os.path.join(FEAT, f"{name}.json")))
    start = np.concatenate([[0], np.cumsum(n)[:-1]])
    return dict(x=x, start=start, n=n, lab=np.array(lab))

def sub_bank(b, mask):
    return dict(x=b["x"], start=b["start"][mask], n=b["n"][mask], lab=b["lab"][mask])

def sample_batch(b, k, L, tail, rng):
    idx = rng.integers(0, len(b["n"]), k)
    o = np.zeros((k, L, 40), np.float32)
    x = b["x"]
    for q, j in enumerate(idx):
        n = int(b["n"][j])
        s = int(b["start"][j])
        if tail:
            # Slight end jitter so model triggers smoothly across the word end
            jit = int(rng.integers(0, 10))
            end = max(1, n - jit)
            a = max(0, end - L)
            v = x[s + a:s + end]
        else:
            a = int(rng.integers(0, max(1, n - L)))
            v = x[s + a:s + min(n, a + L)]
        o[q, L - len(v):] = v
    return o * 0.0390625

def sample_hard(hb, sources, k, L, rng):
    # Balanced source sampling across talk(0,4), music(1,5), close(2), own(3)
    # so close_0 cannot drown out real talk/music/own hard negatives!
    s_arr = hb["src"]
    talk_idx = np.where((s_arr == 0) | (s_arr == 4))[0]
    mus_idx = np.where((s_arr == 1) | (s_arr == 5))[0]
    cls_idx = np.where(s_arr == 2)[0]
    own_idx = np.where(s_arr == 3)[0]
    pools = []
    for p, wt in ((talk_idx, 0.45), (mus_idx, 0.22), (cls_idx, 0.20), (own_idx, 0.13)):
        if len(p) > 0:
            pools.append((p, wt))
    if not pools:
        idx = rng.integers(0, len(hb["n"]), k)
    else:
        wsum = sum(wt for _, wt in pools)
        chosen = []
        rem = k
        for i, (p, wt) in enumerate(pools):
            cnt = rem if i == len(pools) - 1 else int(round(k * wt / wsum))
            cnt = max(0, min(rem, cnt))
            if cnt > 0:
                chosen.append(rng.choice(p, size=cnt, replace=True))
                rem -= cnt
        idx = np.concatenate(chosen)
        rng.shuffle(idx)
    o = np.zeros((k, L, 40), np.float32)
    for q, j in enumerate(idx):
        src_i = int(hb["src"][j])
        if src_i >= len(sources) or sources[src_i] is None:
            continue
        s = int(hb["start"][j])
        n = int(hb["n"][j])
        jit = int(rng.integers(0, 6))
        end = max(1, n - jit)
        x = sources[src_i]
        v = x[s + max(0, end - L):s + end]
        o[q, L - len(v):] = v
    return o * 0.0390625

def convert_tflite(model, fl, L, out_dir, out_name="lexa_last.tflite"):
    cfg = dict(
        train_dir=out_dir, stride=fl.stride, window_step_ms=10,
        spectrogram_length=L, spectrogram_length_final_layer=17,
        training_input_shape=(L, 40), mel_num_filters=40,
        feature_type="mfcc_op", preprocess="raw", return_softmax=0,
    )
    stream_dir = os.path.join(out_dir, "stream")
    os.makedirs(stream_dir, exist_ok=True)
    utils.convert_model_saved(model, cfg, "stream", modes.Modes.STREAM_INTERNAL_STATE_INFERENCE)
    saved = os.path.join(out_dir, "stream")
    rng = np.random.default_rng(7)
    def rep():
        first = np.zeros((fl.stride, 40), np.float32)
        first[0, 1] = 26.0
        yield [first[None]]
        for nm in ("pos_0", "mine_0", "talk_0", "music_0", "own_0", "close_0"):
            p = os.path.join(FEAT, f"{nm}.u16")
            if not os.path.exists(p):
                continue
            x = np.memmap(p, np.uint16, "r").reshape(-1, 40)
            for _ in range(12):
                a = int(rng.integers(0, max(1, len(x) - 330)))
                for i in range(0, 300, fl.stride):
                    yield [np.asarray(x[a + i:a + i + fl.stride], np.float32)[None] * 0.0390625]
    c = tf.lite.TFLiteConverter.from_saved_model(saved)
    c.optimizations = {tf.lite.Optimize.DEFAULT}
    c._experimental_variable_quantization = True
    c.target_spec.supported_ops = {tf.lite.OpsSet.TFLITE_BUILTINS_INT8}
    c.inference_input_type = tf.int8
    c.inference_output_type = tf.uint8
    c.representative_dataset = tf.lite.RepresentativeDataset(rep)
    b = c.convert()
    out_path = os.path.join(out_dir, out_name)
    open(out_path, "wb").write(b)
    print(f"Converted TFLite: {out_path} ({len(b)} bytes)", flush=True)
    return out_path

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out_dir")
    ap.add_argument("steps", type=int)
    ap.add_argument("--net", default="")
    ap.add_argument("--start", default="")
    ap.add_argument("--hard", default="")
    ap.add_argument("--with-mine", default="all", choices=["half", "all"])
    ap.add_argument("--exclude-ends", default="", help="Comma-separated ends file numbers to strictly exclude")
    ap.add_argument("--ends-batch", type=int, default=12)
    ap.add_argument("--out-name", default="lexa_last.tflite")
    ap.add_argument("--no-last-tflite", action="store_true")
    ap.add_argument("--seed", type=int, default=17)
    ap.add_argument("--nw-max", type=float, default=12.0)
    ap.add_argument("--lr-mul", type=float, default=0.0)
    ap.add_argument("--own-batch", type=int, default=14)
    ap.add_argument("--hard-batch", type=int, default=32)
    args = ap.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    if args.net:
        net_args = json.loads(args.net) if args.net.startswith("[") else json.load(open(args.net))
    else:
        net_args = ["--pointwise_filters", "88,88,88,88", "--repeat_in_block", "1,1,1,1",
                    "--mixconv_kernel_sizes", "[5],[7,11],[9,15],[23]", "--residual_connection", "0,0,0,0",
                    "--first_conv_filters", "44", "--first_conv_kernel_size", "5", "--stride", "3"]
    json.dump(net_args, open(os.path.join(args.out_dir, "net.json"), "w"))

    p = argparse.ArgumentParser()
    mixednet.model_parameters(p)
    fl = p.parse_args(net_args)
    drop = mixednet.spectrogram_slices_dropped(fl)
    L = drop + fl.stride * 17
    B = 128
    rng = np.random.default_rng(args.seed)

    pos = load_bank("pos_0")
    mine = load_bank("mine_0")
    close = load_bank("close_0")
    talk = load_bank("talk_0")
    music = load_bank("music_0")
    own = load_bank("own_0")

    # Reserve last 15 min of talk_0 and music_0 for internal validation (NEVER used in training!)
    val_frames = 15 * 60 * 100
    t_cut = max(1, len(talk["n"]) - 30)
    vtalk_x = talk["x"][talk["start"][t_cut]:]
    talk = sub_bank(talk, np.arange(len(talk["n"])) < t_cut)

    m_cut = max(1, len(music["n"]) - 30)
    vmusic_x = music["x"][music["start"][m_cut]:]
    music = sub_bank(music, np.arange(len(music["n"])) < m_cut)

    # Validation split for pos/close/mine (strictly internal checkpointing)
    rng_v = np.random.default_rng(9)
    vp_mask = rng_v.random(len(pos["n"])) < 0.08
    vpos, pos = sub_bank(pos, vp_mask), sub_bank(pos, ~vp_mask)
    vc_mask = rng_v.random(len(close["n"])) < 0.08
    vclose, close = sub_bank(close, vc_mask), sub_bank(close, ~vc_mask)
    m_num = np.array([int(str(l).split("_")[1]) for l in mine["lab"]])
    hold = (m_num % 2) == 1
    vmine = sub_bank(mine, hold)
    tmine = mine if args.with_mine == "all" else sub_bank(mine, ~hold)

    # Load ends_pos (cut-out recordings of a real voice) and STRICTLY exclude held-out fold files!
    ends = None
    excl = {s.strip() for s in args.exclude_ends.split(",") if s.strip()}
    ends_p = os.path.join(FEAT, "ends_pos.u16")
    if os.path.exists(ends_p) and args.ends_batch > 0:
        eb = load_bank("ends_pos")
        if excl:
            keep = np.array([str(l) not in excl for l in eb["lab"]])
            ends = sub_bank(eb, keep)
            assert len(set(str(l) for l in ends["lab"]) & excl) == 0, "LEAK in ends_pos!"
            print(f"ends_pos: kept {len(ends['n'])}/{len(eb['n'])} clips; strictly excluded {sorted(excl)} ({len(eb['n'])-len(ends['n'])} copies removed)", flush=True)
        else:
            ends = eb
            print(f"ends_pos: kept ALL {len(ends['n'])} clips (no holdout)", flush=True)

    hb = None
    talk1 = load_bank("talk_1") if os.path.exists(os.path.join(FEAT, "talk_1.u16")) else None
    music1 = load_bank("music_1") if os.path.exists(os.path.join(FEAT, "music_1.u16")) else None
    sources = [talk["x"], music["x"], close["x"], own["x"],
               talk1["x"] if talk1 else None, music1["x"] if music1 else None]
    if args.hard and os.path.exists(args.hard):
        z = np.load(args.hard)
        hb = dict(src=z["src"], start=z["start"], n=z["n"])
        cnts = {nm: int((hb["src"] == i).sum()) for i, nm in enumerate(["talk0","music0","close0","own0","talk1","music1"])}
        print(f"Loaded {len(hb['n'])} hard windows from {args.hard}: {cnts}", flush=True)

    print(f"Train banks: pos={len(pos['n'])}, mine={len(tmine['n'])}, ends={len(ends['n']) if ends else 0}, close={len(close['n'])}, "
          f"talk={talk['n'].sum()/360000:.2f}h, music={music['n'].sum()/360000:.2f}h, own={own['n'].sum()/360000:.2f}h | "
          f"Val: vpos={len(vpos['n'])}, vmine={len(vmine['n'])}, vclose={len(vclose['n'])}", flush=True)

    model = mixednet.model(fl, (L, 40), B)
    print(f"Model params: {model.count_params()}, input L={L} ({L/100:.2f}s), stride={fl.stride}", flush=True)
    if args.start and os.path.exists(args.start):
        model.load_weights(args.start)
        print(f"Loaded start weights: {args.start}", flush=True)

    if hb is not None:
        if ends:
            eb_n = args.ends_batch
            ob_n = args.own_batch
            hb_n = args.hard_batch
            rem = B - eb_n - ob_n - hb_n
            # Keep balanced pos/mine/close/talk/music in remaining budget
            mix = {"pos": 20, "mine": 8, "ends": eb_n, "close": 16, "talk": 16, "music": 16, "own": ob_n, "hard": hb_n}
            mix["pos"] = max(8, mix["pos"] - (sum(mix.values()) - B))
        else:
            ob_n = args.own_batch
            hb_n = args.hard_batch
            mix = {"pos": 22, "mine": 10, "close": 16, "talk": 17, "music": 17, "own": ob_n, "hard": hb_n}
            mix["pos"] = max(8, mix["pos"] - (sum(mix.values()) - B))
    else:
        if ends:
            eb_n = args.ends_batch
            mix = {"pos": 22, "mine": 10, "ends": eb_n, "close": 20, "talk": 24, "music": 26, "own": args.own_batch}
            mix["pos"] = max(8, mix["pos"] - (sum(mix.values()) - B))
        else:
            mix = {"pos": 26, "mine": 12, "close": 22, "talk": 26, "music": 28, "own": args.own_batch}
            mix["pos"] = max(8, mix["pos"] - (sum(mix.values()) - B))
    # Final safety rebalance
    diff = B - sum(mix.values())
    if diff != 0:
        mix["talk"] = max(4, mix["talk"] + diff)
    assert sum(mix.values()) == B, f"mix sum {sum(mix.values())} != {B} ({mix})"
    print(f"Batch mix: {mix}", flush=True)
    y_vec = np.concatenate([np.full(v, 1.0 if k in ("pos", "mine", "ends") else 0.0) for k, v in mix.items()]).astype(np.float32)[:, None]

    opt = tf.keras.optimizers.Adam(1e-3)
    bce = tf.keras.losses.BinaryCrossentropy(reduction="none")

    @tf.function(jit_compile=False)
    def train_step(x, y, w):
        with tf.GradientTape() as g:
            q = model(x, training=True)
            loss = tf.reduce_mean(bce(y, q) * w)
        grads = g.gradient(loss, model.trainable_variables)
        opt.apply_gradients(zip(grads, model.trainable_variables))
        return loss

    @tf.function
    def infer(x):
        return model(x, training=False)

    def pred_bank(b, k=1024):
        idx = np.linspace(0, len(b["n"]) - 1, max(B, min(len(b["n"]), k) // B * B)).astype(int)
        out = []
        for a in range(0, len(idx), B):
            xb = np.zeros((B, L, 40), np.float32)
            for q, j in enumerate(idx[a:a + B]):
                nn = int(b["n"][j]); s = int(b["start"][j])
                v = b["x"][s + max(0, nn - L):s + nn]
                xb[q, L - len(v):] = v
            out.append(infer(tf.constant(xb * 0.0390625)).numpy()[:, 0])
        return np.concatenate(out)

    def pred_stream(arr, step=12):
        at = np.arange(0, max(1, len(arr) - L), step)
        at = at[:len(at) // B * B]
        out = []
        for a in range(0, len(at), B):
            xb = np.stack([arr[i:i + L] for i in at[a:a + B]]).astype(np.float32) * 0.0390625
            out.append(infer(tf.constant(xb)).numpy()[:, 0])
        return np.concatenate(out) if out else np.zeros(1, np.float32)

    banks = dict(pos=pos, mine=tmine, close=close, talk=talk, music=music, own=own)
    if ends:
        banks["ends"] = ends
    best = -999.0
    t0 = time.time()
    losses = []
    lr_mul = args.lr_mul if args.lr_mul > 0 else (0.45 if args.start else 1.0)
    for s in range(1, args.steps + 1):
        frac = s / args.steps
        lr = 1e-3 if frac < 0.55 else 3e-4 if frac < 0.85 else 1e-4
        if s < 200:
            lr *= s / 200.0
        opt.learning_rate.assign(lr * lr_mul)

        parts = []
        for k, cnt in mix.items():
            if k == "hard":
                parts.append(sample_hard(hb, sources, cnt, L, rng))
            elif k == "talk" and talk1 is not None:
                c1 = cnt // 2
                parts.append(sample_batch(talk, cnt - c1, L, False, rng))
                parts.append(sample_batch(talk1, c1, L, False, rng))
            elif k == "music" and music1 is not None:
                c1 = cnt // 2
                parts.append(sample_batch(music, cnt - c1, L, False, rng))
                parts.append(sample_batch(music1, c1, L, False, rng))
            else:
                parts.append(sample_batch(banks[k], cnt, L, k in ("pos", "mine", "ends", "close"), rng))
        xb = np.concatenate(parts, axis=0)
        # SpecAugment
        for q in range(B):
            if rng.random() < 0.35:
                f = int(rng.integers(0, 36))
                xb[q, :, f:f + int(rng.integers(1, 5))] = 0
            if rng.random() < 0.15:
                a = int(rng.integers(0, L - 12))
                xb[q, a:a + int(rng.integers(2, 10))] = 0

        nw = float(np.interp(frac, [0.0, 0.25, 0.75], [2.0, 6.0, args.nw_max]))
        wv = np.where(y_vec[:, 0] > 0, 1.0, nw).astype(np.float32)
        losses.append(float(train_step(tf.constant(xb), tf.constant(y_vec), tf.constant(wv))))

        if s % 1000 == 0 or s == args.steps:
            ap_ = pred_bank(vpos)
            ac_ = pred_bank(vclose)
            am_ = pred_bank(vmine)
            at_ = pred_stream(vtalk_x)
            amu_ = pred_stream(vmusic_x)
            al = np.concatenate([at_, amu_])
            h = len(al) * 0.12 / 3600.0
            # Threshold targeting ~4 raw alarms/h on combined talk+music (gives <1/h after rule!)
            th = max(0.50, float(np.quantile(al, max(0.0, 1.0 - 4.0 * h / len(al)))))
            score = (0.50 * np.mean(ap_ > th) + 0.50 * np.mean(am_ > th) - 0.5 * np.mean(ac_ > th))
            keep = score > best
            if keep:
                best = score
                model.save_weights(os.path.join(args.out_dir, "best.weights.h5"))
            model.save_weights(os.path.join(args.out_dir, "last.weights.h5"))
            print(f"{s:5d} loss {np.mean(losses[-1000:]):.4f} | >.5 p:{100*np.mean(ap_>.5):4.1f} m:{100*np.mean(am_>.5):4.1f} c:{100*np.mean(ac_>.5):4.1f} "
                  f"t:{(at_>.5).sum():3d} mu:{(amu_>.5).sum():3d} | th={th:.3f} p:{100*np.mean(ap_>th):4.1f} m:{100*np.mean(am_>th):4.1f} c:{100*np.mean(ac_>th):4.1f} "
                  f"| sc={score:.3f} {time.time()-t0:4.0f}s{' BEST' if keep else ''}", flush=True)

    # Convert best & (optionally) last weights to streaming int8 TFLite
    model.load_weights(os.path.join(args.out_dir, "best.weights.h5"))
    convert_tflite(model, fl, L, args.out_dir, args.out_name)
    if not args.no_last_tflite:
        model.load_weights(os.path.join(args.out_dir, "last.weights.h5"))
        convert_tflite(model, fl, L, args.out_dir, "last.tflite")

if __name__ == "__main__":
    main()
