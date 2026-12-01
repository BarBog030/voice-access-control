import os
import time
import torch
import numpy as np
import functools
from concurrent.futures import ThreadPoolExecutor
import subprocess
import argparse
import json
import sys

import config
import voice_features
from model_factory import get_model
import matplotlib.pyplot as plt
from sklearn.metrics import roc_curve, auc, det_curve


def run_inference(features, model):
    """
    Run inference on the model using the provided features to get an embedding of an utterance.
    """
    model.eval()
    with torch.no_grad():
        if config.USE_SLIDING_WINDOW_INFERENCE:
            # Use sliding window inference if enabled
            sliding_windows = voice_features.get_sliding_window_features(features)
            if not sliding_windows:
                return None
            batch_input = torch.from_numpy(np.stack(sliding_windows)).float().to(config.DEVICE)
            batch_output = model(batch_input)
            aggregated_output = torch.mean(batch_output, dim=0)
        else:
            batch_input = torch.from_numpy(features).unsqueeze(0).float().to(config.DEVICE)
            aggregated_output = model(batch_input)[0]  # shape: (256,)

        return aggregated_output.cpu().numpy()
    

def cosine_similarity(embedding1, embedding2):
    """
    Calculate cosine similarity between two embeddings.
    """
    cos = torch.nn.CosineSimilarity(dim=0, eps=1e-6)
    return cos(torch.from_numpy(embedding1), torch.from_numpy(embedding2)).item()

    
def compute_single_triplet_scores(i, features_dict, model):
    """
    Get labels and scores from a single triplet
    """
    anchor, positive, negative = voice_features.get_anchor_positive_negative_features_from_pickle(features_dict)
    anchor_embedding = run_inference(anchor, model)
    positive_embedding = run_inference(positive, model)
    negative_embedding = run_inference(negative, model)

    if (anchor_embedding is None or
        positive_embedding is None or
        negative_embedding is None):
        return ([], [])
    
    triplet_labels = [1, 0]
    triplet_scores = [cosine_similarity(anchor_embedding, positive_embedding),
                      cosine_similarity(anchor_embedding, negative_embedding)]
    print(f"Triplets evaluated: {i+1}/{config.NUM_EVAL_TRIPLETS}")
    return (triplet_labels, triplet_scores)


def compute_triplet_scores(test_features_dict, model):
    """
    Compute cosine similarity triplet scores for the given utterances from
    test data using the trained model, using ThreadPoolExecutor.
    """
    labels = []
    scores = []

    fetcher = functools.partial(
        compute_single_triplet_scores,
        features_dict=test_features_dict,
        model=model
    )

    with ThreadPoolExecutor(max_workers=config.NUMBER_OF_PROCESSES) as executor:
        while config.NUM_EVAL_TRIPLETS > len(labels) // 2:
            batch_start = len(labels) // 2
            batch_end = config.NUM_EVAL_TRIPLETS
            futures = list(executor.map(fetcher, range(batch_start, batch_end)))

            before = len(labels)
            for triplet_labels, triplet_scores in futures:
                labels += triplet_labels
                scores += triplet_scores
            if len(labels) == before:
                raise ValueError("No valid inference triplets; check feature lengths and model settings")

    print(f"Evaluated {len(labels) // 2} triplets in total")
    return labels, scores


def compute_eer(labels, scores):
    """
    Compute Equal Error Rate (EER) from the labels and scores.
    """
    if len(labels) != len(scores) or len(labels) == 0:
        raise ValueError("EER requires nonempty labels and scores of equal length")
    if any(label not in (0, 1) for label in labels) or not np.isfinite(scores).all():
        raise ValueError("EER requires binary labels and finite scores")
    num_pos = sum(labels)
    num_neg = len(labels) - num_pos
    if num_pos == 0 or num_neg == 0:
        raise ValueError("EER requires both positive and negative pairs")
    if not np.isfinite(config.EVAL_THRESHOLD_STEP) or config.EVAL_THRESHOLD_STEP <= 0:
        raise ValueError("EVAL_THRESHOLD_STEP must be finite and positive")

    eer_threshold = None
    eer = None
    min_delta = float("inf")
    threshold = 0.0
    while threshold <= 1.0:
        accept = [score >= threshold for score in scores]
        fa = [a and (1-l) for a, l in zip(accept, labels)]
        fr = [(1-a) and l for a, l in zip(accept, labels)]
        far = sum(fa) / (len(labels) - sum(labels))
        frr = sum(fr) / sum(labels)
        delta = abs(far - frr)
        if delta < min_delta:
            min_delta = delta
            eer_threshold = threshold
            eer = (far + frr) / 2
        threshold += config.EVAL_THRESHOLD_STEP
    
    return eer, eer_threshold


def plot_roc_curve(labels, scores, title="ROC Curve"):
    """
    Plot ROC curve using labels and scores.
    """
    fpr, tpr, thresholds = roc_curve(labels, scores)
    roc_auc = auc(fpr, tpr)

    plt.figure(figsize=(8, 6))
    plt.plot(fpr, tpr, color='darkorange',
             lw=2, label=f'ROC curve (area = {roc_auc:.2f})')
    plt.plot([0, 1], [0, 1], color='navy', lw=2, linestyle='--')
    plt.xlim([0.0, 1.0])
    plt.ylim([0.0, 1.05])
    plt.xlabel('False Positive Rate')
    plt.ylabel('True Positive Rate')
    plt.title(title)
    plt.legend(loc="lower right")
    plt.grid(True)
    plt.show()

def plot_det_curve(labels, scores, eer, eer_threshold, title="DET Curve", num_points=2, step=3, x_max=0.3, y_max=0.2):
    """
    Plot DET curve with EER point plus N spaced points before and after, using different colors.
    """
    fpr, fnr, thresholds = det_curve(labels, scores)

    # Find index of threshold closest to eer_threshold
    idx_closest = np.argmin(np.abs(thresholds - eer_threshold))

    # Collect spaced indices: center (EER) + num_points left/right with step
    idx_points = [idx_closest]
    for n in range(1, num_points + 1):
        if idx_closest - n * step >= 0:
            idx_points.append(idx_closest - n * step)
        if idx_closest + n * step < len(thresholds):
            idx_points.append(idx_closest + n * step)
    idx_points = sorted(idx_points)

    # Define colors (use matplotlib colormap)
    cmap = plt.get_cmap('tab10')
    colors = [cmap(i % 10) for i in range(len(idx_points))]

    plt.figure(figsize=(8, 6))
    plt.plot(fpr, fnr, color='purple', lw=2, label='DET curve')

    # Plot additional neighbor points (FPR, FNR, threshold)
    for color, i in zip(colors, idx_points):
        if i == idx_closest:
            # Official EER point
            plt.scatter(fpr[i], fnr[i], color='red', s=70, zorder=5,
                        label=f'EER = {eer * 100:.2f}%, Thr = {eer_threshold:.3f}')
        else:
            # Neighbor points with FPR/FNR
            plt.scatter(fpr[i], fnr[i], color=color, s=50, zorder=5,
                        label=f'FPR={fpr[i]*100:.2f}%, FNR={fnr[i]*100:.2f}%, Thr={thresholds[i]:.3f}')

    plt.xlabel('False Positive Rate (FPR)')
    plt.ylabel('False Negative Rate (FNR)')
    plt.title(title)
    plt.xlim(0, x_max)
    plt.ylim(0, y_max)
    plt.grid(True)
    plt.legend(loc="upper right")
    plt.show()



def run_eval_subprocess(model_path):
    result = subprocess.run(
        [sys.executable, os.path.join(os.path.dirname(__file__), "model_evaluation_gpu_batch.py"), "--model", model_path, "--test_pickle", config.EVAL_FEATURES_PICKLE_PATH_LIBRISPEECH],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        universal_newlines=True
    )

    if result.returncode:
        raise RuntimeError(f"Development evaluation failed:\n{result.stderr.strip()}")
    try:
        output = json.loads(result.stdout.strip().splitlines()[-1])
        return output["eer"], output["eer_threshold"]
    except Exception as e:
        print("Failed to parse eval output:\n", result.stdout)
        print("stderr:\n", result.stderr)
        raise e
    
            
def execute_evaluation():
    """
    Function to execute the evaluation of the saved model.
    """
    start_time = time.time()
    print("Starting evaluation...")

    test_features_dict = voice_features.get_features_from_pickle(config.TEST_FEATURES_PICKLE_PATH_LIBRISPEECH)
    test_features_dict = {uid: features for uid, features in test_features_dict.items() if features.shape[0] >= config.SEQ_LEN_SLIDING_WINDOW}
    print(f"Loaded evaluation data: {config.TEST_FEATURES_PICKLE_PATH_LIBRISPEECH}")

    model = get_model(saved_model_path=config.MODEL_PATH)
    print(f"Loaded model from: {config.MODEL_PATH}")

    labels, scores = compute_triplet_scores(test_features_dict, model)
    print("Triplet scores computed")

    eer, eer_threshold = compute_eer(labels, scores)
    print(f"Equal Error Rate (EER): {eer:.2f}")

    # Plot ROC curve
    plot_roc_curve(labels, scores, title=f"ROC Curve (EER: {eer * 100:.2f}%)")

    # Plot DET curve
    plot_det_curve(labels, scores, eer, eer_threshold, title=f"DET Curve (EER: {eer * 100:.2f}%)", num_points=2, step=350, x_max=0.3, y_max=0.2)

    eval_time = time.time() - start_time
    print(f"Evaluation completed in {eval_time:.2f} seconds")
    print(f"eer_threshold: {eer_threshold}, eer: {eer}")


def execute_evaluation_during_training():
    parser = argparse.ArgumentParser()
    parser.add_argument("--model", type=str, required=True)
    parser.add_argument("--test_pickle", type=str, required=True)
    args = parser.parse_args()

    # Run evaluation
    eval_features_dict = voice_features.get_features_from_pickle(args.test_pickle)
    model = get_model(saved_model_path=args.model)

    eval_features_dict = {uid: features for uid, features in eval_features_dict.items() if features.shape[0] >= config.SEQ_LEN_SLIDING_WINDOW}

    labels, scores = compute_triplet_scores(eval_features_dict, model)
    eer, eer_threshold = compute_eer(labels, scores)

    # Print result as JSON
    print(json.dumps({
        "eer": eer,
        "eer_threshold": eer_threshold
    }))


if __name__ == "__main__":

    if "--model" in sys.argv:
        execute_evaluation_during_training()
    else:
        execute_evaluation()
