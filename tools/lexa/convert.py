"""Makes the small program file for the chip out of a trained network. usage: convert.py RUN [best|last]  ->  RUN/lexa.tflite"""
import sys, os, json, argparse, numpy as np, time
sys.path.insert(0, "mww"); os.environ["TF_CPP_MIN_LOG_LEVEL"] = "3"
import tensorflow as tf
from microwakeword import mixednet, utils
from microwakeword.layers import modes
R = sys.argv[1]; W = sys.argv[2] if len(sys.argv) > 2 else "best"; net = f"{R}/net.json" if os.path.exists(f"{R}/net.json") else "net.json"
p = argparse.ArgumentParser(); mixednet.model_parameters(p); fl = p.parse_args(json.load(open(net))); L = mixednet.spectrogram_slices_dropped(fl) + 3 * 17
m = mixednet.model(fl, (L, 40), 1); m.load_weights(f"{R}/{W}.weights.h5")
cfg = dict(train_dir=R, stride=3, window_step_ms=10, spectrogram_length=L, spectrogram_length_final_layer=17, training_input_shape=(L, 40), mel_num_filters=40, feature_type="mfcc_op", preprocess="raw", return_softmax=0)
q = utils.convert_model_saved(m, cfg, "stream", modes.Modes.STREAM_INTERNAL_STATE_INFERENCE)
rng = np.random.default_rng(1)
def rep():
    first = np.zeros((3, 40), np.float32); first[0, 1] = 26.0; yield [first[None]]
    for n in ("pos_0", "mine_0", "talk_0", "noise_0", "own_0", "close_0"):
        x = np.memmap(f"feat/{n}.u16", np.uint16, "r").reshape(-1, 40) if os.path.exists(f"feat/{n}.u16") else np.load(f"feat/{n}.npy", mmap_mode="r")
        for _ in range(14):
            a = rng.integers(0, len(x) - 330)
            for i in range(0, 300, 3): yield [np.asarray(x[a + i:a + i + 3], np.float32)[None] * .0390625]
c = tf.lite.TFLiteConverter.from_saved_model(f"{R}/stream"); c.optimizations = {tf.lite.Optimize.DEFAULT}; c._experimental_variable_quantization = True
c.target_spec.supported_ops = {tf.lite.OpsSet.TFLITE_BUILTINS_INT8}; c.inference_input_type = tf.int8; c.inference_output_type = tf.uint8; c.representative_dataset = tf.lite.RepresentativeDataset(rep)
b = c.convert(); open(f"{R}/lexa.tflite", "wb").write(b); print("program file:", len(b), "bytes")
