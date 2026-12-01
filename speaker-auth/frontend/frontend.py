import streamlit as st
import requests
import os
import wave
import io
import sys
sys.path.append(os.path.dirname(os.path.dirname(__file__)))
from config import MIN_AUDIO_DURATION_SECONDS

API_URL = os.getenv("API_URL", "http://localhost:8000").rstrip("/")


def record_voice(label, key):
    recording = st.audio_input(
        label,
        key=key,
        help="Start recording, speak clearly for 5–8 seconds, then press Stop.",
    )
    if recording is None:
        return None

    audio_bytes = recording.getvalue()
    with wave.open(io.BytesIO(audio_bytes), "rb") as wav_file:
        frames = wav_file.getnframes()
        duration = frames / float(wav_file.getframerate())
    # An empty capture is not a completed voice recording.
    if frames == 0:
        return None
    if duration < MIN_AUDIO_DURATION_SECONDS:
        st.warning(f"⏱️ Recording too short! Please record at least {MIN_AUDIO_DURATION_SECONDS} seconds.")
        return None
    return audio_bytes


def post_audio(*args, **kwargs):
    try:
        return requests.post(*args, **kwargs)
    except requests.RequestException as exc:
        st.error(f"API request failed: {exc}")
        st.stop()


st.set_page_config(page_title="🎙️ Voice Auth System", layout="centered")
st.title("🎙️ Voice Authentication System")

mode = st.radio("Choose mode", ["Register", "Authenticate"])

if mode == "Register":
    st.header("Register a new user")
    reg_method = st.selectbox("Registration method", ["Upload 3 Audio Files (.flac or .wav)", "Record Voice"])

    username = st.text_input("Enter your name")

    if reg_method == "Upload 3 Audio Files (.flac or .wav)":
        files = st.file_uploader("Upload 3 audio files", type=["flac", "wav"], accept_multiple_files=True)

        if st.button("Register") and username and len(files) == 3:
            files_payload = {
                "file1": (f"1.{files[0].name.split('.')[-1]}", files[0]),
                "file2": (f"2.{files[1].name.split('.')[-1]}", files[1]),
                "file3": (f"3.{files[2].name.split('.')[-1]}", files[2]),
            }
            try:
                response = post_audio(
                    f"{API_URL}/register",
                    files={**files_payload, "name": (None, username)},
                    timeout=60
                )

                # Check if request was successful
                if response.ok:
                    try:
                        data = response.json()
                        st.success(f"✅ {data.get('message', 'User registered successfully.')}")
                    except Exception:
                        st.warning("✅ User registered, but couldn't parse server response.")
                else:
                    try:
                        error_data = response.json()
                        st.error(f"❌ Error: {error_data.get('detail', 'Unknown error occurred.')}")
                    except Exception:
                        st.error(f"❌ Request failed with status code {response.status_code}. Check server logs.")

            except requests.exceptions.RequestException as e:
                st.error(f"❌ Request exception: {str(e)}")

    elif reg_method == "Record Voice":
        SENTENCES = [
            "Please say: Technology is changing the way we communicate with the world around us.",
            "Please say: I enjoy taking long walks on quiet evenings and listening to podcasts.",
            "Please say: Artificial intelligence will soon play a key role in healthcare and education."
        ]

        audio_files = []

        for i, sentence in enumerate(SENTENCES, start=1):
            st.markdown(f"### Sentence {i}")
            st.info(sentence)
            audio_files.append(record_voice(f"Record sentence {i}", key=f"rec_{i}"))

        if st.button("Register") and username and all(audio_files):
            files_payload = {
                "file1": ("1.wav", io.BytesIO(audio_files[0]), "audio/wav"),
                "file2": ("2.wav", io.BytesIO(audio_files[1]), "audio/wav"),
                "file3": ("3.wav", io.BytesIO(audio_files[2]), "audio/wav"),
                "name": (None, username)
            }

            try:
                response = post_audio(f"{API_URL}/register", files=files_payload, timeout=60)

                # Check if request was successful
                if response.ok:
                    try:
                        data = response.json()
                        st.success(f"✅ {data.get('message', 'User registered successfully.')}")
                    except Exception:
                        st.warning("✅ User registered, but couldn't parse server response.")
                else:
                    try:
                        error_data = response.json()
                        st.error(f"❌ Error: {error_data.get('detail', 'Unknown error occurred.')}")
                    except Exception:
                        st.error(f"❌ Request failed with status code {response.status_code}. Check server logs.")

            except requests.exceptions.RequestException as e:
                st.error(f"❌ Request exception: {str(e)}")

elif mode == "Authenticate":
    st.header("Authenticate with your voice")

    auth_method = st.selectbox("Choose authentication method", ["Upload File", "Record Voice"])

    if auth_method == "Upload File":
        file = st.file_uploader("Upload a FLAC or WAV file", type=["flac", "wav"])

        if st.button("Authenticate") and file:
            file_extension = file.name.split(".")[-1].lower()
            if file_extension not in ["flac", "wav"]:
                st.error("Only .flac or .wav files are supported.")
            else:
                response = post_audio(
                    f"{API_URL}/authenticate",
                    files={"file": (f"auth.{file_extension}", file)},
                    timeout=60
                )
                if response.status_code == 200:
                    data = response.json()
                    if data["authenticated"]:
                        st.success(f"✅ Authenticated as **{data['matched_user']}**!")
                    else:
                        st.warning("❌ Not recognized. Try again.")
                    st.subheader("🔍 Similarity Scores")
                    for sim in sorted(data["similarities"], key=lambda x: x["similarity"], reverse=True):
                        st.write(f"👤 {sim['username']}: {sim['similarity']:.4f}")
                else:
                    st.error(f"Error: {response.text}")

    elif auth_method == "Record Voice":
        st.markdown(f"### Record your voice (at least {MIN_AUDIO_DURATION_SECONDS} seconds)")
        audio_bytes = record_voice("Record your voice", key="auth_rec")

        if st.button("Authenticate (Recorded)") and audio_bytes:
            response = post_audio(
                f"{API_URL}/authenticate",
                files={"file": ("auth.wav", io.BytesIO(audio_bytes), "audio/wav")},
                timeout=60
            )
            if response.status_code == 200:
                data = response.json()
                if data["authenticated"]:
                    st.success(f"✅ Authenticated as **{data['matched_user']}**!")
                else:
                    st.warning("❌ Not recognized. Try again.")
                st.subheader("🔍 Similarity Scores")
                for sim in sorted(data["similarities"], key=lambda x: x["similarity"], reverse=True):
                    st.write(f"👤 {sim['username']}: {sim['similarity']:.4f}")
            else:
                st.error(f"Error: {response.text}")
