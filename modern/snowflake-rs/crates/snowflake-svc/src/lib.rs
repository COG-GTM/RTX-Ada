//! HTTP service around [`snowflake_core`], mirroring ADO's named-generator
//! factory: generators are registered per `name` and IDs are allocated from
//! the generator matching the requested name.

use std::net::SocketAddr;
use std::sync::Arc;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use axum::extract::{ConnectInfo, Path, Query, State};
use axum::http::{header, HeaderValue, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::routing::{get, post};
use axum::{Json, Router};
use regex::Regex;
use serde::{Deserialize, Serialize};
use snowflake_core::{Layout, Registry, SnowflakeGenerator};
use tower_http::set_header::SetResponseHeaderLayer;
use tracing::{info, warn};

const MAX_COUNT: u64 = 1_000;

/// Service configuration, read from environment variables only.
#[derive(Debug, Clone)]
pub struct Config {
    pub node_id: u64,
    pub epoch_unix_ms: u64,
    pub node_bits: u8,
    pub sequence_bits: u8,
}

impl Config {
    /// `SNOWFLAKE_NODE_ID` (required), `SNOWFLAKE_EPOCH` (unix ms, required),
    /// `SNOWFLAKE_NODE_BITS` / `SNOWFLAKE_SEQ_BITS` (optional, Ada defaults).
    pub fn from_env() -> Result<Self, String> {
        fn var(name: &str) -> Option<String> {
            std::env::var(name).ok().filter(|v| !v.is_empty())
        }
        let node_id = var("SNOWFLAKE_NODE_ID")
            .ok_or("SNOWFLAKE_NODE_ID is required")?
            .parse::<u64>()
            .map_err(|_| "SNOWFLAKE_NODE_ID must be an unsigned integer")?;
        let epoch_unix_ms = var("SNOWFLAKE_EPOCH")
            .ok_or("SNOWFLAKE_EPOCH is required (unix milliseconds)")?
            .parse::<u64>()
            .map_err(|_| "SNOWFLAKE_EPOCH must be unix milliseconds")?;
        let node_bits = match var("SNOWFLAKE_NODE_BITS") {
            Some(v) => v
                .parse::<u8>()
                .map_err(|_| "SNOWFLAKE_NODE_BITS must be a small integer")?,
            None => Layout::default().node_bits(),
        };
        let sequence_bits = match var("SNOWFLAKE_SEQ_BITS") {
            Some(v) => v
                .parse::<u8>()
                .map_err(|_| "SNOWFLAKE_SEQ_BITS must be a small integer")?,
            None => Layout::default().sequence_bits(),
        };
        Ok(Config {
            node_id,
            epoch_unix_ms,
            node_bits,
            sequence_bits,
        })
    }
}

pub struct AppState {
    registry: Registry,
    layout: Layout,
    epoch: SystemTime,
    node_id: u64,
    name_pattern: Regex,
}

impl AppState {
    pub fn new(config: &Config) -> Result<Self, String> {
        let layout =
            Layout::new(config.node_bits, config.sequence_bits).map_err(|e| e.to_string())?;
        let epoch = UNIX_EPOCH + Duration::from_millis(config.epoch_unix_ms);
        // Validate the configuration eagerly by constructing a generator.
        SnowflakeGenerator::new(layout, epoch, config.node_id).map_err(|e| e.to_string())?;
        Ok(AppState {
            registry: Registry::new(),
            layout,
            epoch,
            node_id: config.node_id,
            name_pattern: Regex::new("^[a-zA-Z0-9_-]{1,64}$").expect("static regex"),
        })
    }
}

#[derive(Deserialize)]
pub struct AllocateParams {
    name: Option<String>,
    count: Option<String>,
}

#[derive(Serialize)]
struct AllocateResponse {
    name: String,
    ids: Vec<u64>,
}

#[derive(Serialize)]
struct DecomposeResponse {
    id: u64,
    timestamp_ms: u64,
    node_id: u64,
    sequence: u64,
}

fn generic_error(status: StatusCode) -> Response {
    // SI-11 / V-220641: generic error bodies; detail stays in internal logs.
    (
        status,
        Json(serde_json::json!({"error": "An error occurred"})),
    )
        .into_response()
}

async fn healthz() -> impl IntoResponse {
    Json(serde_json::json!({"status": "ok"}))
}

async fn allocate(
    State(state): State<Arc<AppState>>,
    ConnectInfo(addr): ConnectInfo<SocketAddr>,
    Query(params): Query<AllocateParams>,
) -> Response {
    let client_ip = addr.ip().to_string();

    // SI-10 / V-220631: whitelist validation of all inputs.
    let name = match params.name.as_deref() {
        Some(name) if state.name_pattern.is_match(name) => name.to_string(),
        other => {
            warn!(
                event = "validation_failure",
                client_ip = %client_ip,
                field = "name",
                supplied = ?other.map(|s| s.len()),
                "rejected allocation request: invalid name"
            );
            return generic_error(StatusCode::BAD_REQUEST);
        }
    };
    let count = match params.count.as_deref() {
        None => 1,
        Some(raw) => match raw.parse::<u64>() {
            Ok(count) if (1..=MAX_COUNT).contains(&count) => count,
            _ => {
                warn!(
                    event = "validation_failure",
                    client_ip = %client_ip,
                    field = "count",
                    "rejected allocation request: invalid count"
                );
                return generic_error(StatusCode::BAD_REQUEST);
            }
        },
    };

    if !state.registry.contains(&name) {
        // Lazily register a generator per name (ADO's Set_Generator).
        match SnowflakeGenerator::new(state.layout, state.epoch, state.node_id) {
            Ok(generator) => state.registry.set_generator(&name, generator),
            Err(error) => {
                warn!(event = "generator_error", client_ip = %client_ip, %error,
                      "failed to create generator");
                return generic_error(StatusCode::INTERNAL_SERVER_ERROR);
            }
        }
    }

    let mut ids = Vec::with_capacity(count as usize);
    for _ in 0..count {
        match state.registry.allocate(&name) {
            Some(Ok(id)) => ids.push(id),
            Some(Err(error)) => {
                warn!(event = "allocation_error", client_ip = %client_ip,
                      name = %name, %error, "allocation failed");
                return generic_error(StatusCode::INTERNAL_SERVER_ERROR);
            }
            None => return generic_error(StatusCode::INTERNAL_SERVER_ERROR),
        }
    }

    // AU-2/AU-3 / V-220635: audit-log every allocation.
    info!(
        event = "id_allocation",
        client_ip = %client_ip,
        name = %name,
        count = ids.len(),
        "allocated snowflake IDs"
    );
    Json(AllocateResponse { name, ids }).into_response()
}

async fn decompose_id(
    State(state): State<Arc<AppState>>,
    ConnectInfo(addr): ConnectInfo<SocketAddr>,
    Path(id): Path<String>,
) -> Response {
    let client_ip = addr.ip().to_string();
    let id = match id.parse::<u64>() {
        Ok(id) => id,
        Err(_) => {
            warn!(event = "validation_failure", client_ip = %client_ip, field = "id",
                  "rejected decompose request: invalid id");
            return generic_error(StatusCode::BAD_REQUEST);
        }
    };
    let parts = snowflake_core::decompose(state.layout, id);
    info!(event = "id_decompose", client_ip = %client_ip, id, "decomposed snowflake ID");
    Json(DecomposeResponse {
        id,
        timestamp_ms: parts.timestamp_ms,
        node_id: parts.node_id,
        sequence: parts.sequence,
    })
    .into_response()
}

/// Build the router with the security headers required on every response
/// (SC-8 TLS termination is a deployment requirement; see README).
pub fn build_router(state: Arc<AppState>) -> Router {
    Router::new()
        .route("/healthz", get(healthz))
        .route("/v1/ids", post(allocate))
        .route("/v1/ids/:id/decompose", get(decompose_id))
        .with_state(state)
        .layer(SetResponseHeaderLayer::overriding(
            header::STRICT_TRANSPORT_SECURITY,
            HeaderValue::from_static("max-age=31536000; includeSubDomains"),
        ))
        .layer(SetResponseHeaderLayer::overriding(
            header::X_FRAME_OPTIONS,
            HeaderValue::from_static("DENY"),
        ))
        .layer(SetResponseHeaderLayer::overriding(
            header::X_CONTENT_TYPE_OPTIONS,
            HeaderValue::from_static("nosniff"),
        ))
        .layer(SetResponseHeaderLayer::overriding(
            header::CONTENT_SECURITY_POLICY,
            HeaderValue::from_static("default-src 'self'"),
        ))
}
