import unittest
import os
import random
import numpy as np
import torch

import data_processing
import voice_features
import config
import lstm
import model_evaluation
import train_nn_online

######################################################################
# Test Helper Methods
######################################################################

# Helper function to get random audio path
def get_random_audio_path(csv_path):
    """
    Reads a CSV file and returns a random audio file path.

    Args:
        csv_path (str): Path to the CSV file.

    Returns:
        str: A randomly selected audio file path from the CSV.
    """
    speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
    all_utterances = [utterance for utterances in speakers_utterances.values() for utterance in utterances]
    if not all_utterances:
        raise ValueError(f"No audio file paths found in CSV: {csv_path}")
    return random.choice(all_utterances)


######################################################################
#
######################################################################



######################################################################
# Tests
######################################################################

class BaseTest(unittest.TestCase):
    def setUp(self):
        self.csv_paths = [
            config.TEST_DATA_CSV_PATH_LIBRISPEECH,
            config.TRAIN_DATA_CSV_PATH_LIBRISPEECH
        ]

        self.SPEAKER_LABEL_ID = -3  #  For LibriSpeech Speaker ID is the third last element in the path


class TestDataProcessing(BaseTest):
    
    def test_get_speaker_utterances_from_csv(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)

                for speaker_id, utterance_paths in speakers_utterances.items():
                    for path in utterance_paths:
                        self.assertEqual(
                            speaker_id,
                            path.split(os.sep)[self.SPEAKER_LABEL_ID],
                            f"Speaker ID {speaker_id} not found in the correct position in path {path} for CSV {csv_path}"
                        )

    def test_get_anchor_positive_negative_triplets(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
                anchor_positive_negative_triplet = data_processing.get_anchor_positive_negative_triplets(speakers_utterances)

                anchor_speaker, positive_speaker, negative_speaker = anchor_positive_negative_triplet
                self.assertEqual(
                    anchor_speaker.split(os.sep)[self.SPEAKER_LABEL_ID],
                    positive_speaker.split(os.sep)[self.SPEAKER_LABEL_ID],
                    f"Anchor speaker {anchor_speaker} and positive speaker {positive_speaker} should be the same"
                )
                self.assertNotEqual(
                    anchor_speaker.split(os.sep)[self.SPEAKER_LABEL_ID],
                    negative_speaker.split(os.sep)[self.SPEAKER_LABEL_ID],
                    f"Anchor speaker {anchor_speaker} and negative speaker {negative_speaker} should not be the same"
                )


class TestVoiceFeatures(BaseTest):

    def test_get_mfccs(self): 
        random_trainset_audio_path = get_random_audio_path(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH)
        mfccs = voice_features.get_mfccs(random_trainset_audio_path)
        self.assertTrue(mfccs.shape[0] > 0, f"MFCC shape {mfccs.shape} is invalid for audio path {random_trainset_audio_path}")
        self.assertTrue(mfccs.shape[1] == config.N_MFCC, f"MFCC shape {mfccs.shape} is invalid for audio path {random_trainset_audio_path}")

    def test_get_anchor_positive_negative_mfccs(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
                anchor_mfcc, positive_mfcc, negative_mfcc = voice_features.get_anchor_positive_negative_mfccs(speakers_utterances)
                self.assertTrue(anchor_mfcc.shape[0] > 0, f"Anchor MFCC shape {anchor_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(anchor_mfcc.shape[1] == config.N_MFCC, f"Anchor MFCC shape {anchor_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(positive_mfcc.shape[0] > 0, f"Positive MFCC shape {positive_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(positive_mfcc.shape[1] == config.N_MFCC, f"Positive MFCC shape {positive_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(negative_mfcc.shape[0] > 0, f"Negative MFCC shape {negative_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(negative_mfcc.shape[1] == config.N_MFCC, f"Negative MFCC shape {negative_mfcc.shape} is invalid for CSV {csv_path}")

    def test_trim_mfccs_sequence(self):
        random_trainset_audio_path = get_random_audio_path(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH)
        mfccs = voice_features.get_mfccs(random_trainset_audio_path)
        trimmed_mfccs = voice_features.trim_mfccs_sequence(mfccs)
        self.assertTrue(trimmed_mfccs.shape[0] == config.SEQ_LEN, f"Trimmed MFCC shape {trimmed_mfccs.shape} is invalid for audio path {random_trainset_audio_path}")
        self.assertTrue(trimmed_mfccs.shape[1] == config.N_MFCC, f"Trimmed MFCC shape {trimmed_mfccs.shape} is invalid for audio path {random_trainset_audio_path}")


    def test_get_trimmed_anchor_pos_neg_mfccs(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                # Load the speaker utterances from the CSV
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)

                # Get the trimmed anchor, positive, and negative MFCCs triplet
                anchor_mfcc, positive_mfcc, negative_mfcc = voice_features.get_trimmed_anchor_pos_neg_mfccs(None, speakers_utterances)
                
                # Check the shape of each MFCC sequence (anchor, positive, and negative)
                self.assertTrue(anchor_mfcc.shape[0] == config.SEQ_LEN, f"Anchor MFCC shape {anchor_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(anchor_mfcc.shape[1] == config.N_MFCC, f"Anchor MFCC shape {anchor_mfcc.shape} is invalid for CSV {csv_path}")

                self.assertTrue(positive_mfcc.shape[0] == config.SEQ_LEN, f"Positive MFCC shape {positive_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(positive_mfcc.shape[1] == config.N_MFCC, f"Positive MFCC shape {positive_mfcc.shape} is invalid for CSV {csv_path}")

                self.assertTrue(negative_mfcc.shape[0] == config.SEQ_LEN, f"Negative MFCC shape {negative_mfcc.shape} is invalid for CSV {csv_path}")
                self.assertTrue(negative_mfcc.shape[1] == config.N_MFCC, f"Negative MFCC shape {negative_mfcc.shape} is invalid for CSV {csv_path}")

                # Check that the triplet is stacked correctly into a 3D array
                triplet_mfccs = np.stack([anchor_mfcc, positive_mfcc, negative_mfcc])
                self.assertEqual(triplet_mfccs.shape[0], 3, f"Triplet dimension 0 is not 3 for CSV {csv_path}")
                self.assertEqual(triplet_mfccs.shape[1], config.SEQ_LEN, f"Triplet dimension 1 is not {config.SEQ_LEN} for CSV {csv_path}")
                self.assertEqual(triplet_mfccs.shape[2], config.N_MFCC, f"Triplet dimension 2 is not {config.N_MFCC} for CSV {csv_path}")



    def test_get_batch_anchor_pos_neg_mfccs(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
                batch_mfccs = voice_features.get_batch_anchor_pos_neg_mfccs(speakers_utterances, config.BATCH_SIZE)
                self.assertTrue(batch_mfccs.shape[0] == 3 * config.BATCH_SIZE, f"Batch MFCC shape {batch_mfccs.shape} is invalid for CSV {csv_path}")
                self.assertTrue(batch_mfccs.shape[1] == config.SEQ_LEN, f"Batch MFCC shape {batch_mfccs.shape} is invalid for CSV {csv_path}")
                self.assertTrue(batch_mfccs.shape[2] == config.N_MFCC, f"Batch MFCC shape {batch_mfccs.shape} is invalid for CSV {csv_path}")

    def test_get_sliding_window_mfccs(self):
        random_trainset_audio_path = get_random_audio_path(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH)
        mfccs = voice_features.get_mfccs(random_trainset_audio_path)
        sliding_window_mfccs = voice_features.get_sliding_window_mfccs(mfccs)
        self.assertEqual(sliding_window_mfccs[0].shape, (config.SEQ_LEN, config.N_MFCC), f"Sliding window MFCC shape {sliding_window_mfccs[0].shape} is invalid for audio path {random_trainset_audio_path}")

    def test_get_anchor_positive_negative_mfccs_from_pickle(self):
        test_mfcc_dict = voice_features.get_mfccs_from_pickle(config.TEST_MFCC_PICKLE_PATH_LIBRISPEECH)
        anchor_mfcc, positive_mfcc, negative_mfcc = voice_features.get_anchor_positive_negative_mfccs_from_pickle(test_mfcc_dict)
        self.assertTrue(anchor_mfcc.shape[0] > 0, f"Anchor MFCC shape {anchor_mfcc.shape} is invalid for pickle {config.TEST_MFCC_PICKLE_PATH_LIBRISPEECH}")
        self.assertTrue(anchor_mfcc.shape[1] == config.N_MFCC, f"Anchor MFCC shape {anchor_mfcc.shape} is invalid for pickle {config.TEST_MFCC_PICKLE_PATH_LIBRISPEECH}")
        self.assertTrue(positive_mfcc.shape[0] > 0, f"Positive MFCC shape {positive_mfcc.shape} is invalid for pickle {config.TEST_MFCC_PICKLE_PATH_LIBRISPEECH}")
        

class TestTrainNN(BaseTest):

    def test_NN_triplet_loss(self):
        anchor_embedding = torch.tensor([0.0, 1.0])
        positive_embedding = torch.tensor([0.0, 1.0])
        negative_embedding = torch.tensor([0.0, 1.0])
        loss = lstm.NN_triplet_loss(anchor_embedding, positive_embedding, negative_embedding)
        loss_val = loss.data.numpy().item()
        self.assertAlmostEqual(loss_val, config.TRIPLET_LOSS_MARGIN)

    def test_NN_triplet_loss_from_batch_output(self):
        batch_output = torch.tensor([
            [0.0, 1.0],
            [0.0, 1.0],
            [0.0, 1.0]
        ])
        loss = lstm.NN_triplet_loss_from_batch_output(batch_output, batch_size=1)
        self.assertAlmostEqual(loss.data.numpy().item(), config.TRIPLET_LOSS_MARGIN)

    def test_NN_triplet_loss_from_batch_output_2(self):
        batch_output = torch.tensor([
            [0.6, 0.8], [-0.8, 0.6], [0.6, 0.8],
            [0.6, 0.8], [-0.8, 0.6], [0.6, 0.8]
        ])
        loss = lstm.NN_triplet_loss_from_batch_output(batch_output, batch_size=2)
        self.assertAlmostEqual(loss.data.numpy().item(), 1 + config.TRIPLET_LOSS_MARGIN)


class TestModelEvaluation(BaseTest):
    def setUp(self):
        self.speakers_utterances = data_processing.get_speaker_utterances_from_csv(config.TEST_DATA_CSV_PATH_LIBRISPEECH)

    def test_run_unilstm_inference(self):
        config.BIDIRECTIONAL = False
        config.BATCH_OUTPUT_AGGREGATION_MEAN = False
        config.USE_SLIDING_WINDOW_INFERENCE = True
        self.model = lstm.NN_get_model(saved_model_path=None)
        random_trainset_audio_path = get_random_audio_path(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH)
        mfccs = voice_features.get_mfccs(random_trainset_audio_path)
        embedding = model_evaluation.run_inference(mfccs, self.model)
        self.assertEqual(embedding.shape, (config.LSTM_HIDDEN_SIZE,), f"Embedding shape {embedding.shape} is invalid for audio path {random_trainset_audio_path}")

    def test_run_bilstm_inference(self):
        config.BIDIRECTIONAL = True
        config.BATCH_OUTPUT_AGGREGATION_MEAN = True
        config.USE_SLIDING_WINDOW_INFERENCE = True
        self.model = lstm.NN_get_model(saved_model_path=None)
        random_trainset_audio_path = get_random_audio_path(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH)
        mfccs = voice_features.get_mfccs(random_trainset_audio_path)
        embedding = model_evaluation.run_inference(mfccs, self.model)
        self.assertEqual(embedding.shape, (config.LSTM_HIDDEN_SIZE * 2,), f"Embedding shape {embedding.shape} is invalid for audio path {random_trainset_audio_path}")
    
    def test_run_bilstm_full_sequence_inference(self):
        config.BIDIRECTIONAL = True
        config.BATCH_OUTPUT_AGGREGATION_MEAN = False
        config.USE_SLIDING_WINDOW_INFERENCE = False
        self.model = lstm.NN_get_model(saved_model_path=None)
        random_trainset_audio_path = get_random_audio_path(config.TRAIN_DATA_CSV_PATH_LIBRISPEECH)
        mfccs = voice_features.get_mfccs(random_trainset_audio_path)
        embedding = model_evaluation.run_inference(mfccs, self.model)
        self.assertEqual(embedding.shape, (config.LSTM_HIDDEN_SIZE * 2,), f"Embedding shape {embedding.shape} is invalid for audio path {random_trainset_audio_path}")

    def test_cosine_similarity(self):
        embedding1 = np.array([0.6, 0.8, 0.0])
        embedding2 = np.array([0.6, 0.8, 0.0])
        similarity = model_evaluation.cosine_similarity(embedding1, embedding2)
        self.assertAlmostEqual(similarity, 1.0)

        embedding1 = np.array([0.6, 0.8, 0.0])
        embedding2 = np.array([0.8, -0.6, 0.0])
        similarity = model_evaluation.cosine_similarity(embedding1, embedding2)
        self.assertAlmostEqual(similarity, 0.0)

        embedding1 = np.array([0.6, 0.8, 0.0])
        embedding2 = np.array([0.8, 0.6, 0.0])
        similarity = model_evaluation.cosine_similarity(embedding1, embedding2)
        self.assertAlmostEqual(similarity, 0.96)

        embedding1 = np.array([0.6, 0.8, 0.0])
        embedding2 = np.array([0.0, 0.8, -0.6])
        similarity = model_evaluation.cosine_similarity(embedding1, embedding2)
        self.assertAlmostEqual(similarity, 0.64)

    def test_compute_single_triplet_scores(self):
        config.BIDIRECTIONAL = True  
        config.BATCH_OUTPUT_AGGREGATION_MEAN = False  
        self.model = lstm.NN_get_model(saved_model_path=None)
        for i in range(1):
            triplet_labels, triplet_scores = model_evaluation.compute_single_triplet_scores(i, self.speakers_utterances, self.model)
            self.assertEqual(len(triplet_labels), 2, f"Triplet labels length {len(triplet_labels)} is invalid")
            self.assertEqual(len(triplet_scores), 2, f"Triplet scores length {len(triplet_scores)} is invalid")
            self.assertTrue(all(isinstance(label, int) for label in triplet_labels), f"Triplet labels {triplet_labels} are not all integers")
            self.assertTrue(all(isinstance(score, float) for score in triplet_scores), f"Triplet scores {triplet_scores} are not all floats")
            self.assertTrue(all(0 <= score <= 1 for score in triplet_scores), f"Triplet scores {triplet_scores} are not all between 0 and 1")

    def test_compute_triplet_scores(self):
        config.BIDIRECTIONAL = True  
        config.BATCH_OUTPUT_AGGREGATION_MEAN = True  
        config.NUM_EVAL_TRIPLETS = 3
        self.model = lstm.NN_get_model(saved_model_path=None)
        labels, scores = model_evaluation.compute_triplet_scores(self.speakers_utterances, self.model)
        self.assertListEqual(labels, [1, 0, 1, 0, 1, 0])
        self.assertEqual(len(scores), 6)

    def test_compute_eer(self):
        labels = [0, 0, 0, 0, 0, 1, 1, 1, 1, 1]
        scores = [0.2, 0.3, 0.4, 0.59, 0.6, 0.588, 0.602, 0.7, 0.8, 0.9]
        eer, eer_threshold = model_evaluation.compute_eer(labels, scores)
        self.assertAlmostEqual(eer, 0.2)
        self.assertAlmostEqual(eer_threshold, 0.59)


class TestTrainNnOnline(BaseTest):
    
    def test_get_batch_embeddings_with_labels(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
                model = lstm.NN_get_model(saved_model_path=None)
                batch_embeddings, batch_labels = train_nn_online.get_batch_embeddings_with_labels(speakers_utterances, model)
                self.assertEqual(batch_embeddings.shape[0], config.N_SPEAKERS_PER_BATCH * config.N_UTTERANCES_PER_SPEAKER, f"Batch embeddings shape {batch_embeddings.shape} is invalid for CSV {csv_path}")
                self.assertEqual(batch_embeddings.shape[1], config.LSTM_HIDDEN_SIZE * 2, f"Batch embeddings shape {batch_embeddings.shape} is invalid for CSV {csv_path}")
                self.assertEqual(len(batch_labels), config.N_SPEAKERS_PER_BATCH * config.N_UTTERANCES_PER_SPEAKER, f"Batch labels length {len(batch_labels)} is invalid for CSV {csv_path}")


    def test_online_triplet_loss(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
                model = lstm.NN_get_model(saved_model_path=None)
                batch_embeddings, batch_labels = train_nn_online.get_batch_embeddings_with_labels(speakers_utterances, model)
                loss, active_triplets = train_nn_online.online_triplet_loss(batch_embeddings, batch_labels, config.TRIPLET_LOSS_MARGIN)
                self.assertTrue(loss >= 0, f"Loss {loss} is negative for CSV {csv_path}")
                self.assertTrue(active_triplets >= 0, f"Active triplets {active_triplets} is negative for CSV {csv_path}")

    
    # def test_online_triplet_loss_parallel(self):
    #     for csv_path in self.csv_paths:
    #         with self.subTest(csv_path=csv_path):
    #             speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
    #             model = train_nn.NN_get_model(saved_model_path=None)
    #             batch_embeddings, batch_labels = train_nn_online.get_batch_embeddings_with_labels(speakers_utterances, model)
    #             loss, active_triplets = train_nn_online.online_triplet_loss_parallel(batch_embeddings, batch_labels, config.TRIPLET_LOSS_MARGIN)
    #             self.assertTrue(loss >= 0, f"Loss {loss} is negative for CSV {csv_path}")
    #             self.assertTrue(active_triplets >= 0, f"Active triplets {active_triplets} is negative for CSV {csv_path}")


    def test_NN_train_online(self):
        for csv_path in self.csv_paths:
            with self.subTest(csv_path=csv_path):
                num_of_steps = 10
                speakers_utterances = data_processing.get_speaker_utterances_from_csv(csv_path)
                loss_func_outcomes = train_nn_online.NN_train_online(speakers_utterances, num_of_steps, None)
                self.assertTrue(loss_func_outcomes, f"Loss function outcomes are empty for CSV {csv_path}")

    

######################################################################
#
######################################################################
        