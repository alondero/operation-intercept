#!/usr/bin/env python3
"""
image_analyzer.py — Interface to MiniMax image-01 API for visual diagnosis.

This module provides AI-powered image analysis as a fallback when pixel
comparison detects anomalies but can't identify the specific cause.

Usage:
  python3 scripts/image_analyzer.py --image /tmp/screenshot.bmp --prompt "Describe HUD panel issues"

Environment:
  MINIMAX_API_KEY   API key for MiniMax service
  MINIMAX_BASE_URL  Base URL (default: https://api.minimax.io/anthropic/v1)

Note: image-01 integration is pending API credential discovery.
      Until then, this module provides a stub that returns no-op results.
"""

import argparse
import base64
import json
import os
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).parent.parent.resolve()


def load_image_base64(filepath):
    """Load image as base64 for API submission."""
    with open(filepath, "rb") as f:
        return base64.b64encode(f.read()).decode("utf-8")


def analyze_image(image_path, prompt, api_key=None, base_url=None):
    """
    Submit image to MiniMax image-01 API for analysis.

    Args:
        image_path: Path to screenshot to analyze
        prompt: Question/prompt about the image
        api_key: MiniMax API key (from env if not provided)
        base_url: API base URL

    Returns:
        str: Analysis result text, or error message
    """
    api_key = api_key or os.environ.get("MINIMAX_API_KEY")
    base_url = base_url or os.environ.get(
        "MINIMAX_BASE_URL", "https://api.minimax.io/anthropic/v1"
    )

    if not api_key:
        return "ERROR: No MINIMAX_API_KEY found in environment"

    # Convert image to base64
    image_b64 = load_image_base64(image_path)

    # Build request to image-01 endpoint
    # Note: This is a placeholder - actual endpoint may differ
    endpoint = f"{base_url}/images/generations"

    payload = {
        "model": "image-01",
        "prompt": prompt,
        "image_base64": image_b64,
    }

    # Use httpx or urllib to make the request
    try:
        import httpx

        with httpx.Client() as client:
            response = client.post(
                endpoint,
                json=payload,
                headers={"Authorization": f"Bearer {api_key}"},
                timeout=30.0,
            )
            if response.status_code == 200:
                result = response.json()
                return result.get("text", json.dumps(result))
            else:
                return f"ERROR: HTTP {response.status_code}: {response.text}"
    except ImportError:
        return "ERROR: httpx not installed (pip install httpx)"
    except Exception as e:
        return f"ERROR: {str(e)}"


def main():
    parser = argparse.ArgumentParser(
        description="Analyze game screenshot using MiniMax image-01 API"
    )
    parser.add_argument("--image", type=Path, required=True, help="Screenshot to analyze")
    parser.add_argument(
        "--prompt",
        default="Describe what's wrong with this image compared to expected. Focus on UI rendering issues.",
        help="Analysis prompt",
    )
    parser.add_argument("--verbose", action="store_true", help="Print raw response")

    args = parser.parse_args()

    if not args.image.exists():
        print(f"ERROR: Image not found: {args.image}")
        sys.exit(1)

    print(f"Analyzing: {args.image}")
    print(f"Prompt: {args.prompt}")

    result = analyze_image(args.image, args.prompt)

    if args.verbose:
        print(f"\nRaw result:\n{result}")
    else:
        print(f"\nAnalysis:\n{result}")

    sys.exit(0)


if __name__ == "__main__":
    main()