
import time
import torch
import numpy as np
import argparse
import json
import sys
import config
import voice_features
from model_factory import get_model


def cosine_sim_gpu(x1, x2):
    return torch.nn.functional.cosine_similarity(x1, x2, dim=1)


def run_triplet_batch_inference(triplets, model):
    model.eval()
    with torch.no_grad():
        # Stack all triplets into (3 * N, T, F)
        flat_input = np.concatenate([np.expand_dims(x, 0) for triplet in triplets for x in triplet], axis=0)
        batch_tensor = torch.from_numpy(flat_input).float().to(config.DEVICE)

        # Run model once
        embeddings = model(batch_tensor)  # shape: (3N, emb_dim)

        # Split into triplets
        emb_triplets = embeddings.view(len(triplets), 3, -1)
        return emb_triplets


def compute_triplet_scores_gpu(test_features_dict, model):
    labels, scores = [], []
    raw_triplets = []

    # Step 1: Collect all potential triplets
    for _ in range(config.NUM_EVAL_TRIPLETS):
        anchor, positive, negative = voice_features.get_anchor_positive_negative_features_from_pickle(test_features_dict)
        raw_triplets.append((anchor, positive, negative))

    # Step 2: Find global minimum length across valid triplets
    lengths = [
        min(a.shape[0], p.shape[0], n.shape[0])
        for (a, p, n) in raw_triplets
    ]
    valid_lengths = [l for l in lengths if l >= config.SEQ_LEN_SLIDING_WINDOW]

    if not valid_lengths:
        raise ValueError("No valid triplets found with sufficient length.")

    global_min_len = min(valid_lengths)

    # Step 3: Filter + trim triplets to global min length
    triplets = [
        (a[:global_min_len], p[:global_min_len], n[:global_min_len])
        for (a, p, n), l in zip(raw_triplets, lengths)
        if l >= global_min_len
    ]

    print(f"Evaluating {len(triplets)} triplets at {global_min_len} frames on {config.DEVICE}...")

    # Step 4: Run in mini-batches
    batch_size = 64  # adjust if needed for memory
    model.eval()

    for i in range(0, len(triplets), batch_size):
        mini_batch = triplets[i:i + batch_size]

        flat_input = np.concatenate(
            [np.expand_dims(x, 0) for triplet in mini_batch for x in triplet],
            axis=0
        )
        batch_tensor = torch.from_numpy(flat_input).float().to(config.DEVICE)

        with torch.no_grad():
            embeddings = model(batch_tensor)  # shape: (3 * B, emb_dim)
            emb_triplets = embeddings.view(len(mini_batch), 3, -1)

            anchors = emb_triplets[:, 0, :]
            positives = emb_triplets[:, 1, :]
            negatives = emb_triplets[:, 2, :]

            pos_scores = torch.nn.functional.cosine_similarity(anchors, positives, dim=1)
            neg_scores = torch.nn.functional.cosine_similarity(anchors, negatives, dim=1)

        for j in range(len(mini_batch)):
            labels += [1, 0]
            scores += [pos_scores[j].item(), neg_scores[j].item()]
            print(f"Triplets evaluated: {i + j + 1}/{len(triplets)}")

    return labels, scores


def compute_eer(labels, scores):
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
        far = sum(fa) / num_neg
        frr = sum(fr) / num_pos
        delta = abs(far - frr)
        if delta < min_delta:
            min_delta = delta
            eer_threshold = threshold
            eer = (far + frr) / 2
        threshold += config.EVAL_THRESHOLD_STEP
    return eer, eer_threshold


def execute_evaluation():
    start_time = time.time()
    print(f"Starting batched evaluation on {config.DEVICE}...")

    test_features_dict = voice_features.get_features_from_pickle(config.TEST_FEATURES_PICKLE_PATH_LIBRISPEECH)
    print(f"Loaded evaluation data: {config.TEST_FEATURES_PICKLE_PATH_LIBRISPEECH}")

    model = get_model(saved_model_path=config.MODEL_PATH)
    print(f"Loaded model from: {config.MODEL_PATH}")

    labels, scores = compute_triplet_scores_gpu(test_features_dict, model)
    print("Triplet scores computed")

    eer, eer_threshold = compute_eer(labels, scores)
    print(f"Equal Error Rate (EER): {eer * 100:.2f}%")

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

    labels, scores = compute_triplet_scores_gpu(eval_features_dict, model)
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
