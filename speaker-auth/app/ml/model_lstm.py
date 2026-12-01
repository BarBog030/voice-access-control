import os
import torch
import torch.nn as nn
import torch.nn.functional as F

from app.ml.model_base import NN_BaseModel
from config import USE_LOGMEL, N_LOGMEL, N_MFCC, LSTM_HIDDEN_SIZE, BIDIRECTIONAL, USE_ATTENTION, USE_STAT_POOLING, LSTM_NUM_LAYERS, DEVICE, BATCH_OUTPUT_AGGREGATION_MEAN


class NN_LstmFeaturesToEmbeddings(NN_BaseModel):
    
    def __init__(self, saved_model_path=None, emb_dim=256, heads=8):
        super(NN_LstmFeaturesToEmbeddings, self).__init__()

        # Determine input feature dimension
        self.in_feats = N_LOGMEL if USE_LOGMEL else N_MFCC
        self.hid = LSTM_HIDDEN_SIZE
        self.bidir = BIDIRECTIONAL
        self.use_attention = USE_ATTENTION
        self.use_stat_pooling = USE_STAT_POOLING

        # 1) Bi-LSTM
        self.lstm = nn.LSTM(
            input_size=self.in_feats,
            hidden_size=self.hid,
            num_layers=LSTM_NUM_LAYERS,
            batch_first=True,
            bidirectional=self.bidir
        ).to(DEVICE)


        if self.use_attention:

            # Calculate output dimension from LSTM
            lstm_out_dim = self.hid * (2 if self.bidir else 1)

            self.tanh = nn.Tanh()
            if self.use_stat_pooling:
                self.att_linear = nn.Linear(lstm_out_dim, 1, bias=False).to(DEVICE)
                projection_input_dim = lstm_out_dim * 2
            else:
                # 2) Multi-head self attention
                self.att_linear = nn.Linear(lstm_out_dim, heads, bias=False).to(DEVICE)

                # Calculate projection input dimension
                projection_input_dim = lstm_out_dim * heads

            # 3) Projection layer followed by batch normalization
            self.fc = nn.Linear(projection_input_dim, emb_dim, bias=False).to(DEVICE)
            self.bn = nn.BatchNorm1d(emb_dim).to(DEVICE)
        
        if saved_model_path:
            self._load_from(saved_model_path)

    def _NN_batch_output_aggregate(self, batch_output):
        """
        Aggregate batch output.
        """
        if BATCH_OUTPUT_AGGREGATION_MEAN:
            # In case of speaker embeddings, we usually want to average the output of the LSTM
            # as we want it to represet entire sequentce within the batch
            return torch.mean(batch_output, dim=1, keepdim=False)
        else:
            # take the last output of the LSTM
            return batch_output[:, -1, :]


    def forward(self, batch_input: torch.Tensor) -> torch.Tensor:
        """
        Forward propagation of the neural network.
        Args:
            x (torch.Tensor): Input tensor with shape (batch_size, seq_len, input_size).
        Returns:
            torch.Tensor: Output embeddings from the LSTM.
        """
        lstm_output, _ = self.lstm(batch_input.to(DEVICE))

        if not self.use_attention:
            # If attention is not used, return the last output of the LSTM
            pooled = self._NN_batch_output_aggregate(lstm_output)
            return F.normalize(pooled, p=2, dim=1)  # L2 normalization for cosine similarity
        else:
            # === Attention or Statistics Pooling ===
            e = self.tanh(self.att_linear(lstm_output))     # (B,T,H)
            alpha = torch.softmax(e, dim=1)               # (B,T,H)

            if self.use_stat_pooling:
                # Statistics pooling: mean and std
                mean = torch.sum(alpha * lstm_output, dim=1)  # (B,H)
                std = torch.sqrt(torch.sum(alpha * (lstm_output - mean.unsqueeze(1)) ** 2, dim=1) + 1e-9)  # (B,H)
                pooled = torch.cat((mean, std), dim=1)  # (B,H*2)
            else:
                # Attention pooling: weighted sum of LSTM outputs
                # Apply attention weights using einsum
                attended = torch.einsum("bth,btc->bhc", alpha, lstm_output)  # (B,H,C)
                 # Reshape for projection layer
                pooled = attended.reshape(attended.size(0), -1)  # (B,H*C)


            # Project to embedding dimension with batch normalization
            embedding = self.fc(pooled)
            embedding = self.bn(embedding)
            
            return F.normalize(embedding, p=2, dim=1)
        

def get_lstm_model(saved_model_path=None):
    """
    Get the neural network model or load it from saved model.
    """
    return NN_LstmFeaturesToEmbeddings(saved_model_path=saved_model_path, heads=8).to(DEVICE)
    