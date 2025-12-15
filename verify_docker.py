import urllib.request
import json
import time

def check_url(url, name):
    print(f"Checking {name} at {url}...")
    try:
        with urllib.request.urlopen(url, timeout=2) as response:
            print(f"  [OK] Status: {response.status}")
            return True
    except Exception as e:
        print(f"  [FAIL] {e}")
        return False

def check_backend_data():
    url = "http://localhost:8000/api/groups"
    print(f"Checking Backend Data at {url}...")
    try:
        with urllib.request.urlopen(url, timeout=2) as response:
            data = json.load(response)
            print(f"  [OK] Groups Found: {len(data)}")
            return True
    except Exception as e:
        print(f"  [FAIL] {e}")
        return False

# Check Frontend
fe = check_url("http://localhost", "Frontend")

# Check Backend root
be = check_url("http://localhost:8000/", "Backend Root")

# Check Backend Data
data = False
if be:
    data = check_backend_data()

if fe and be and data:
    print("\nSUCCESS: All Docker services accessible.")
else:
    print("\nFAILURE: Some services are not accessible.")
