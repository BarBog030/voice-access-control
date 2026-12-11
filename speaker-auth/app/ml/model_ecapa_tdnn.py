"""Encoder from speaker-id/ecapa_tdnn.py; preserves checkpoint layer names."""
import torch
import torch.nn as nn
import torch.nn.functional as F
import config
from app.ml.model_base import NN_BaseModel

class SEModule(nn.Module):
    def __init__(self, channels, bottleneck=128):
        super(SEModule, self).__init__()
        self.avg_pool = nn.AdaptiveAvgPool1d(1)
        self.fc1 = nn.Linear(channels, bottleneck)
        self.fc2 = nn.Linear(bottleneck, channels)

    def forward(self, x):
        batch_size, channels, seq_len = x.size()
        y = self.avg_pool(x).view(batch_size, channels)
        y = F.relu(self.fc1(y))
        y = torch.sigmoid(self.fc2(y))
        y = y.view(batch_size, channels, 1)
        return x * y

class Conv1dBlock(nn.Module):
    def __init__(self, in_channels, out_channels, kernel_size, dilation=1):
        super(Conv1dBlock, self).__init__()
        self.conv = nn.Conv1d(
            in_channels, out_channels, kernel_size,
            stride=1,
            padding=(kernel_size - 1) // 2 * dilation,
            dilation=dilation
        )
        self.bn = nn.BatchNorm1d(out_channels)
        self.relu = nn.ReLU()

    def forward(self, x):
        return self.relu(self.bn(self.conv(x)))

class ResidualBlock(nn.Module):
    def __init__(self, channels, kernel_size, dilation):
        super(ResidualBlock, self).__init__()
        self.conv1 = Conv1dBlock(channels, channels, kernel_size, dilation)
        self.conv2 = Conv1dBlock(channels, channels, kernel_size, dilation)
        self.se = SEModule(channels)

    def forward(self, x):
        residual = x
        x = self.conv1(x)
        x = self.conv2(x)
        x = self.se(x)
        return x + residual

class ECAPA_TDNN(NN_BaseModel):
    def __init__(self, saved_model_path=None, emb_dim=256, channels=512,
                 kernel_sizes=(5, 3, 3, 3, 1), dilations=(1, 2, 3, 4, 1)):
        super(ECAPA_TDNN, self).__init__()

        in_feats = config.INPUT_FEATURES

        self.conv1 = Conv1dBlock(in_feats, channels, kernel_sizes[0])

        self.res_blocks = nn.ModuleList([
            ResidualBlock(channels, kernel_sizes[i], dilations[i])
            for i in range(1, len(kernel_sizes))
        ])

        self.conv2 = Conv1dBlock(channels, channels, kernel_sizes[-1])

        # Attention mechanism for attentive statistical pooling
        self.attention = nn.Sequential(
            nn.Conv1d(channels, channels, kernel_size=1),
            nn.Tanh(),
            nn.Conv1d(channels, channels, kernel_size=1),
            nn.Softmax(dim=2)
        )

        self.bn = nn.BatchNorm1d(channels * 2)
        self.fc = nn.Linear(channels * 2, emb_dim)
        self.bn_final = nn.BatchNorm1d(emb_dim)

        if saved_model_path:
            self._load_from(saved_model_path)

    def forward(self, x):
        x = x.transpose(1, 2)  # (B, F, T)

        x = self.conv1(x)

        for res_block in self.res_blocks:
            x = res_block(x)

        x = self.conv2(x)

        # Attention-based statistical pooling
        att_weights = self.attention(x)  # (B, C, T)
        mean = torch.sum(x * att_weights, dim=2)
        variance = torch.sum(x**2 * att_weights, dim=2) - mean**2
        std = torch.sqrt(torch.clamp(variance, min=0.0) + 1e-9)
        pooled = torch.cat([mean, std], dim=1)  # (B, 2C)

        pooled = self.bn(pooled)
        embeddings = self.fc(pooled)
        embeddings = self.bn_final(embeddings)
        embeddings = F.normalize(embeddings, p=2, dim=1)
        return embeddings

def get_ecapa_tdnn_model(saved_model_path=None):
    return ECAPA_TDNN(saved_model_path=saved_model_path).to(config.DEVICE)
