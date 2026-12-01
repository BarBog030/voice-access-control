"""Small administration UI; authorization is enforced by the API."""
import os
import requests
import streamlit as st

API_URL = os.getenv("API_URL", "http://localhost:8000").rstrip("/")
st.title("Speaker administration")
key = st.text_input("Administrator API key", type="password")
if key:
    headers = {"X-Admin-Key": key}
    try:
        response = requests.get(f"{API_URL}/admin/users", headers=headers, timeout=30)
        response.raise_for_status()
        for user in response.json():
            st.write(f"{user['username']} — {user['created_at']}")
            confirm = st.checkbox("Confirm deletion", key=f"confirm_{user['id']}")
            if st.button("Delete user", key=f"delete_{user['id']}", disabled=not confirm):
                result = requests.delete(f"{API_URL}/admin/users/{user['id']}", headers=headers, timeout=30)
                result.raise_for_status()
                st.rerun()
    except (requests.RequestException, ValueError) as exc:
        st.error(f"Administration request failed: {exc}")
