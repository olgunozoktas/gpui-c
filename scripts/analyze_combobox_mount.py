"""Summarize paired picker trials, keeping the two builds in the same session draw."""
import argparse
import json
from pathlib import Path

from analyze_kit_pair import analyze_pair
from paired_kit import GROUPS, SIDES

STAGES = ("mount","first","combined","miss","last")


def analyze(data):
    return analyze_pair(data,STAGES,8,("mountedBytes","afterDestroyBytes"),("mount","first"))


if __name__=="__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("raw",type=Path)
    data = json.loads(parser.parse_args().raw.read_text())
    data["summary"] = analyze(data)
    print(json.dumps(data,separators=(",",":")))
