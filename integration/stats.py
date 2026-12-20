"""Print one UNC server snapshot. Run once per refresh, never per player."""
from datetime import datetime, timezone
import json
import time
from urllib.request import HTTPRedirectHandler, Request, build_opener

URL = "http://connect.unc-bo2.fun:20801/stats.json"


class DirectOnly(HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


def counts(data, now):
    keys = ("players", "unique_today", "servers", "time")
    if not isinstance(data, dict) or any(type(data.get(k)) is not int or data[k] < 0 for k in keys):
        raise ValueError("invalid counts")
    if not -60 <= now - data["time"] <= 300:
        raise ValueError("snapshot is stale or the local clock is off")
    return {k: data[k] for k in keys}


def read_snapshot():
    request = Request(URL, headers={"User-Agent": "UNC-NetworkCode/1.0"})
    with build_opener(DirectOnly()).open(request, timeout=5) as response:
        raw = response.read(65537)
        if len(raw) > 65536:
            raise ValueError("unexpected response size")
        return counts(json.loads(raw), time.time())


if __name__ == "__main__":
    try:
        snapshot = read_snapshot()
    except (OSError, ValueError) as exc:
        raise SystemExit(f"UNC counts unavailable ({exc})") from None
    stamp = datetime.fromtimestamp(snapshot["time"], timezone.utc)
    print(f"{stamp:%Y-%m-%d %H:%M UTC} | {snapshot['players']} online | "
          f"{snapshot['unique_today']} unique today | {snapshot['servers']} servers")
