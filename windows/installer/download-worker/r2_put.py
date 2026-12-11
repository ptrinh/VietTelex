#!/usr/bin/env python3
"""Upload one file to an R2 bucket through R2's S3 API (stdlib only).

  CLOUDFLARE_ACCOUNT_ID=<id> CLOUDFLARE_R2_TOKEN=<api token> \
      r2_put.py <bucket> <key> <file> [content-type]
  … r2_put.py --delete <bucket> <key>

For CI: a Cloudflare API token limited to ONE bucket ("Workers R2 Storage Bucket Item Write")
is refused by the REST endpoint wrangler uses, but works on the S3 API, where the access key id
is the token's id and the secret is the SHA-256 of the token value (Cloudflare R2 docs,
"Authentication"). Nothing is printed but the result line.
"""
import datetime, hashlib, hmac, json, os, sys, urllib.error, urllib.parse, urllib.request


def env(name):
    v = os.environ.get(name, "")
    if not v:
        sys.exit(f"missing environment variable {name}")
    return v


def token_id(token):
    req = urllib.request.Request("https://api.cloudflare.com/client/v4/user/tokens/verify",
                                 headers={"Authorization": f"Bearer {token}"})
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.load(r)["result"]["id"]


def sign(key, msg):
    return hmac.new(key, msg.encode(), hashlib.sha256).digest()


def request(method, bucket, key, body=b"", content_type=None):
    account, token = env("CLOUDFLARE_ACCOUNT_ID"), env("CLOUDFLARE_R2_TOKEN")
    access, secret = token_id(token), hashlib.sha256(token.encode()).hexdigest()
    host = f"{account}.r2.cloudflarestorage.com"
    path = "/" + urllib.parse.quote(f"{bucket}/{key}", safe="/-_.~")
    now = datetime.datetime.now(datetime.timezone.utc)
    amz, day = now.strftime("%Y%m%dT%H%M%SZ"), now.strftime("%Y%m%d")
    digest = hashlib.sha256(body).hexdigest()
    headers = {"host": host, "x-amz-content-sha256": digest, "x-amz-date": amz}
    if content_type:
        headers["content-type"] = content_type
    names = sorted(headers)
    canonical = "\n".join([method, path, "", "".join(f"{n}:{headers[n]}\n" for n in names),
                           ";".join(names), digest])
    scope = f"{day}/auto/s3/aws4_request"
    to_sign = "\n".join(["AWS4-HMAC-SHA256", amz, scope, hashlib.sha256(canonical.encode()).hexdigest()])
    k = sign(sign(sign(sign(("AWS4" + secret).encode(), day), "auto"), "s3"), "aws4_request")
    sig = hmac.new(k, to_sign.encode(), hashlib.sha256).hexdigest()
    headers["authorization"] = (f"AWS4-HMAC-SHA256 Credential={access}/{scope}, "
                                f"SignedHeaders={';'.join(names)}, Signature={sig}")
    req = urllib.request.Request(f"https://{host}{path}", data=body if method == "PUT" else None,
                                 method=method, headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=300) as r:
            return r.status
    except urllib.error.HTTPError as e:
        sys.exit(f"R2 {method} {bucket}/{key}: HTTP {e.code} {e.read(300).decode(errors='replace')}")


def main():
    a = sys.argv[1:]
    if len(a) == 3 and a[0] == "--delete":
        print(f"deleted {a[1]}/{a[2]} (HTTP {request('DELETE', a[1], a[2])})")
    elif len(a) in (3, 4):
        body = open(a[2], "rb").read()
        status = request("PUT", a[0], a[1], body, a[3] if len(a) == 4 else "application/octet-stream")
        print(f"uploaded {a[0]}/{a[1]} ({len(body)} bytes, HTTP {status})")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
