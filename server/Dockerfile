FROM python:3.14-slim

ENV PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1
WORKDIR /srv

# Copied first so Docker only reinstalls packages when this file changes
COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY pytest.ini .
COPY app ./app

# Don't run as root
RUN useradd --system merlin
USER merlin

CMD ["uvicorn", "app.main:app", "--host", "0.0.0.0", "--port", "8000"]
