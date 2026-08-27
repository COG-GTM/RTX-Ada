//! HTTP-level tests: validation, security headers, allocation behavior.

use std::net::SocketAddr;
use std::sync::Arc;
use std::time::{SystemTime, UNIX_EPOCH};

use snowflake_svc::{build_router, AppState, Config};

async fn start_server() -> SocketAddr {
    let epoch_ms = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .unwrap()
        .as_millis() as u64
        - 1_000;
    let config = Config {
        node_id: 7,
        epoch_unix_ms: epoch_ms,
        node_bits: 10,
        sequence_bits: 12,
    };
    let state = Arc::new(AppState::new(&config).expect("state"));
    let listener = tokio::net::TcpListener::bind("127.0.0.1:0").await.unwrap();
    let addr = listener.local_addr().unwrap();
    tokio::spawn(async move {
        axum::serve(
            listener,
            build_router(state).into_make_service_with_connect_info::<SocketAddr>(),
        )
        .await
        .unwrap();
    });
    addr
}

async fn http(
    addr: SocketAddr,
    method: &str,
    path: &str,
) -> (u16, Vec<(String, String)>, serde_json::Value) {
    use tokio::io::{AsyncReadExt, AsyncWriteExt};
    let mut stream = tokio::net::TcpStream::connect(addr).await.unwrap();
    let request =
        format!("{method} {path} HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
    stream.write_all(request.as_bytes()).await.unwrap();
    let mut raw = Vec::new();
    stream.read_to_end(&mut raw).await.unwrap();
    let text = String::from_utf8_lossy(&raw);
    let (head, body) = text.split_once("\r\n\r\n").unwrap();
    let mut lines = head.lines();
    let status: u16 = lines
        .next()
        .unwrap()
        .split_whitespace()
        .nth(1)
        .unwrap()
        .parse()
        .unwrap();
    let headers = lines
        .filter_map(|l| l.split_once(": "))
        .map(|(k, v)| (k.to_ascii_lowercase(), v.to_string()))
        .collect();
    let json = serde_json::from_str(body.trim()).unwrap_or(serde_json::Value::Null);
    (status, headers, json)
}

fn header<'a>(headers: &'a [(String, String)], name: &str) -> Option<&'a str> {
    headers
        .iter()
        .find(|(k, _)| k == name)
        .map(|(_, v)| v.as_str())
}

#[tokio::test]
async fn healthz_ok_with_security_headers() {
    let addr = start_server().await;
    let (status, headers, body) = http(addr, "GET", "/healthz").await;
    assert_eq!(status, 200);
    assert_eq!(body["status"], "ok");
    assert_eq!(
        header(&headers, "strict-transport-security"),
        Some("max-age=31536000; includeSubDomains")
    );
    assert_eq!(header(&headers, "x-frame-options"), Some("DENY"));
    assert_eq!(header(&headers, "x-content-type-options"), Some("nosniff"));
    assert_eq!(
        header(&headers, "content-security-policy"),
        Some("default-src 'self'")
    );
}

#[tokio::test]
async fn allocate_returns_strictly_increasing_ids() {
    let addr = start_server().await;
    let (status, _, body) = http(addr, "POST", "/v1/ids?name=user&count=5").await;
    assert_eq!(status, 200);
    let ids: Vec<u64> = body["ids"]
        .as_array()
        .unwrap()
        .iter()
        .map(|v| v.as_u64().unwrap())
        .collect();
    assert_eq!(ids.len(), 5);
    assert!(ids.windows(2).all(|w| w[0] < w[1]));
}

#[tokio::test]
async fn invalid_inputs_rejected_with_generic_error() {
    let addr = start_server().await;
    for path in [
        "/v1/ids",                                   // missing name
        "/v1/ids?name=bad%20name",                   // whitespace in name
        "/v1/ids?name=%3Cscript%3E",                 // injection characters
        "/v1/ids?name=user&count=0",                 // count below range
        "/v1/ids?name=user&count=1001",              // count above range
        "/v1/ids?name=user&count=abc",               // non-numeric count
        &format!("/v1/ids?name={}", "a".repeat(65)), // name too long
    ] {
        let (status, _, body) = http(addr, "POST", path).await;
        assert_eq!(status, 400, "expected 400 for {path}");
        assert_eq!(
            body["error"], "An error occurred",
            "generic body for {path}"
        );
    }
}

#[tokio::test]
async fn decompose_round_trips_allocated_id() {
    let addr = start_server().await;
    let (_, _, body) = http(addr, "POST", "/v1/ids?name=user&count=1").await;
    let id = body["ids"][0].as_u64().unwrap();
    let (status, _, decomposed) = http(addr, "GET", &format!("/v1/ids/{id}/decompose")).await;
    assert_eq!(status, 200);
    assert_eq!(decomposed["node_id"], 7);
    assert!(decomposed["sequence"].as_u64().unwrap() <= 4095);

    let (status, _, _) = http(addr, "GET", "/v1/ids/notanumber/decompose").await;
    assert_eq!(status, 400);
}
