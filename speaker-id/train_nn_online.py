import os
os.environ["OMP_NUM_THREADS"] = "1"         # For OpenMP (used by many libs)
os.environ["MKL_NUM_THREADS"] = "1"         # For Intel MKL (used by NumPy, SciPy)
os.environ["OPENBLAS_NUM_THREADS"] = "1"    # For OpenBLAS (used by NumPy on some systems)
os.environ["NUMEXPR_NUM_THREADS"] = "1"     # For NumExpr (used internally in NumPy sometimes)

import random
import time
import torch
import numpy as np
import csv
import math
from torch.optim.lr_scheduler import LambdaLR
from torch.amp import autocast, GradScaler

import config
import voice_features
import model_evaluation
from sklearn.preprocessing import LabelEncoder
from model_factory import get_model
from model_utils import NN_save_model


def get_batch_embeddings_with_labels(train_features_dict, model):
    utterances = []
    labels = []

    # Group utterances by speaker.
    speaker_to_utts = {}
    for uid, features in train_features_dict.items():
        speaker_id = uid.split("_")[0]
        speaker_to_utts.setdefault(speaker_id, []).append((uid, features))

    eligible = [speaker for speaker, utterances_for_speaker in speaker_to_utts.items()
                if len(utterances_for_speaker) >= config.N_UTTERANCES_PER_SPEAKER]
    if len(eligible) < config.N_SPEAKERS_PER_BATCH:
        raise ValueError("Not enough speakers with sufficient utterances for a batch")
    for speaker in random.sample(eligible, config.N_SPEAKERS_PER_BATCH):
        for _, features in random.sample(speaker_to_utts[speaker], config.N_UTTERANCES_PER_SPEAKER):
            utterances.append(voice_features.trim_features_sequence(features))
            labels.append(speaker)

    # 2. Convert batch to tensor
    batch_tensor = torch.from_numpy(np.array(utterances, dtype=np.float32)).to(config.DEVICE)
    embeddings = model(batch_tensor)

    # 3. Encode speaker labels as integers
    le = LabelEncoder()
    numeric_labels = le.fit_transform(labels)

    return embeddings, numeric_labels


def online_triplet_loss(embeddings, labels, margin):
    """
    Fast vectorized online triplet loss (PyTorch).
    """
    device = embeddings.device
    labels = torch.tensor(labels, device=device)

    # Compute cosine similarity matrix
    similarity_matrix = torch.matmul(embeddings, embeddings.T)  # shape: (B, B)

    # Expand labels to (B, B) and create masks
    labels_eq = labels.unsqueeze(0) == labels.unsqueeze(1)  # (B, B)
    neg_mask = ~labels_eq                                   # different speaker
    pos_mask = labels_eq.fill_diagonal_(False)  # Same speaker; exclude the anchor itself.

    loss_vals = []

    for i in range(len(labels)):
        anchor_sim = similarity_matrix[i]  # similarity of anchor with all others

        pos_sims = anchor_sim[pos_mask[i]]  # similarities to positives
        neg_sims = anchor_sim[neg_mask[i]]  # similarities to negatives

        if len(pos_sims) == 0 or len(neg_sims) == 0:
            continue

        # Compute triplet loss for all (a,p,n) combinations (broadcast)
        ap = pos_sims.unsqueeze(1)  # (P, 1)
        an = neg_sims.unsqueeze(0)  # (1, N)
        triplet_loss = torch.clamp(an - ap + margin, min=0.0)

        # Keep only positive losses
        active = triplet_loss[triplet_loss > 0]
        if len(active) > 0:
            loss_vals.append(active)

    if not loss_vals:
        return torch.tensor(0.0, requires_grad=True, device=device), 0

    all_losses = torch.cat(loss_vals)
    return torch.mean(all_losses), len(all_losses)


def append_training_log(losses, active_triplets, start):
    """Append only the training steps not already written to the CSV."""
    path = os.path.join(config.LOGS_PATH, "train_logs.csv")
    needs_header = not os.path.exists(path) or os.path.getsize(path) == 0
    with open(path, "a", newline="") as handle:
        writer = csv.writer(handle)
        if needs_header:
            writer.writerow(["step", "loss", "active_triplets"])
        for index in range(start, len(losses)):
            writer.writerow([index, round(losses[index], 6), active_triplets[index]])


def NN_train_online(train_features_dict, num_of_steps, save_model_path):
    start_time = time.time()
    scaler = GradScaler(enabled=config.DEVICE.type == "cuda")
    loss_func_outcomes = []
    active_triplets_log = []
    model = get_model(saved_model_path=config.RESUME_MODEL_PATH)
    model.train()
    os.makedirs(config.LOGS_PATH, exist_ok=True)

    optimizer = torch.optim.Adam(model.parameters(), lr=config.LEARNING_RATE)

    # Add learning rate scheduler here
    warmup_steps = 0
    T_max = 17000
    base_lr = config.LEARNING_RATE
    eta_min = 5e-5

    def lr_lambda(step):
        if step < warmup_steps:
            return (step / warmup_steps) * ((base_lr - eta_min) / base_lr) + (eta_min / base_lr)
        else:
            decay = 0.5 * (1 + math.cos(math.pi * (step - warmup_steps) / (T_max - warmup_steps)))
            return decay * ((base_lr - eta_min) / base_lr) + (eta_min / base_lr)

    scheduler = LambdaLR(optimizer, lr_lambda)

    skipped = 0
    consecutive_skips = 0
    step, last_logged_step = 0, 0

    print(f"Start training with online triplet mining on device: {config.DEVICE}")

    while step < num_of_steps:

        # Get batch input, forward propagate, and get embeddings
        embeddings, labels = get_batch_embeddings_with_labels(train_features_dict, model)
        optimizer.zero_grad()

        # Calculate loss
        with autocast(device_type=config.DEVICE.type, enabled=config.DEVICE.type == "cuda"):
            loss, active_triplets = online_triplet_loss(embeddings, labels, config.TRIPLET_LOSS_MARGIN)

        if active_triplets > 0:
            active_triplets_log.append(active_triplets)
            consecutive_skips = 0
            scaler.scale(loss).backward()
            scaler.step(optimizer)
            scaler.update()
            scheduler.step()

            # Log current learning rate periodically (optional)
            if step % 100 == 0:
                current_lr = optimizer.param_groups[0]['lr']
                print(f"Current learning rate: {current_lr:.6f}")

            loss_func_outcomes.append(loss.item())
            print(f"Step: {step}/{num_of_steps}, Loss: {loss.item():.6f}, Active triplets: {active_triplets}")

            if save_model_path and (step % config.SAVE_MODEL_FREQUENCY == 0):
                checkpoint = save_model_path.replace('.pt', f'.ckpt-{step}.pt')
                NN_save_model(checkpoint, model, loss_func_outcomes, start_time)

                # --- EVALUATION ---
                print("Evaluating model...")

                try:
                    eer, eer_threshold = model_evaluation.run_eval_subprocess(checkpoint)
                    print(f"EER: {eer:.4f}, Threshold: {eer_threshold:.3f}")
                except Exception as e:
                    print("Evaluation failed:", e)
                    eer, eer_threshold = float("nan"), float("nan")

                # Save EER and threshold to a log file
                with open(f"{config.LOGS_PATH}/eval_logs.csv", "a", newline="") as eer_file:
                    eer_writer = csv.writer(eer_file)

                    if step == 0:
                        eer_writer.writerow(["step", "eer", "threshold"])  # write header once

                    eer_writer.writerow([step, round(eer, 6), round(eer_threshold, 6)])

                append_training_log(loss_func_outcomes, active_triplets_log, last_logged_step)
                last_logged_step = len(loss_func_outcomes)

            step += 1

        else:
            skipped += 1
            consecutive_skips += 1
            if consecutive_skips >= 1000:
                raise RuntimeError("Stopped after 1000 batches without active triplets")
            print(f"Skipped batch (no active triplets). Total skipped: {skipped}")

    training_time = time.time() - start_time
    print(f"Training time: {training_time} seconds")

    if save_model_path:
        NN_save_model(save_model_path, model, loss_func_outcomes, start_time)
        if last_logged_step < len(loss_func_outcomes):
            append_training_log(loss_func_outcomes, active_triplets_log, last_logged_step)

    print(f"Training complete. Skipped {skipped} batches.")
    return loss_func_outcomes, active_triplets_log


def execute_training():
    # Load precomputed features (training data)
    train_features_dict = voice_features.get_features_from_pickle(config.TRAIN_FEATURES_PICKLE_PATH_LIBRISPEECH)

    print(f"Training dataset loaded from: {config.TRAIN_FEATURES_PICKLE_PATH_LIBRISPEECH}")
    print(f"Number of train utterances: {len(train_features_dict)}")

    # Development features are loaded by the evaluation subprocess, not twice here.
    print(f"Development feature cache: {config.EVAL_FEATURES_PICKLE_PATH_LIBRISPEECH}")

    # Filter out features with sequence length < config.SEQ_LEN
    train_features_dict = {uid: features for uid, features in train_features_dict.items() if features.shape[0] >= config.SEQ_LEN}

    # Train model
    NN_train_online(
        train_features_dict,
        config.NUM_OF_STEPS,
        config.MODEL_PATH
    )

    print(f"Model saved at: {config.MODEL_PATH}")


if __name__ == '__main__':
    execute_training()
