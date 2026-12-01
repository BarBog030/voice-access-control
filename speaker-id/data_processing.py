import csv
import random


def get_speaker_utterances_from_csv(csv_path):
    """
    Get all utterances from a CSV file, grouped by speaker in dictionary.

    {
        speaker_id1: [utterance1, utterance2, ...],
        speaker_id2: [utterance1, utterance2, ...],
        ...         
    }
    """

    with open(csv_path, 'r') as f:
        reader = csv.reader(f)
        speakers_utterances = {}
        for row in reader:
            if len(row) != 2:
                continue
            speaker_id, utterance = row
            if speaker_id not in speakers_utterances:
                speakers_utterances[speaker_id] = []
            speakers_utterances[speaker_id].append(utterance)
    return speakers_utterances


def get_anchor_positive_negative_triplets(speakers_utterances):
    """
    Get anchor-positive-negative triplet.
    Anchor and positive are utterances from the same speaker.
    Negative is an utterance from a different speaker.
    """
    populated = {speaker: utterances for speaker, utterances in speakers_utterances.items() if len(utterances) > 0}
    anchors = [speaker for speaker, utterances in populated.items() if len(utterances) >= 2]
    if len(populated) < 2 or not anchors:
        raise ValueError("Triplets require two speakers and two utterances from an anchor speaker")

    anchor_speaker = random.choice(anchors)
    negative_speaker = random.choice([speaker for speaker in populated if speaker != anchor_speaker])
    anchor, positive = random.sample(populated[anchor_speaker], 2)
    negative = random.choice(populated[negative_speaker])
    return anchor, positive, negative
