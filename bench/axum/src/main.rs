mod auth;
mod error;
mod model;
mod service;
mod settings;
mod telemetry;

use std::{sync::Arc, time::Duration};

use auth::{Authorized, TokenCheck};
use axum::{
    Json, Router,
    extract::{Path, State, rejection::JsonRejection},
    http::StatusCode,
    routing::{get, put},
};
use axum_tracing_opentelemetry::middleware::OtelAxumLayer;
use deadpool_postgres::{Config, PoolConfig, Runtime, Timeouts};
use error::AppError;
use model::{Fruit, NewFruit, NewPrice};
use service::FruitService;
use settings::{Error, Settings};
use tokio::{
    net::TcpListener,
    signal::unix::{SignalKind, signal},
    time::timeout,
};
use tokio_postgres::NoTls;

#[derive(Clone)]
pub struct AppState {
    fruits: FruitService,
    tokens: Arc<TokenCheck>,
}

async fn get_all(State(state): State<AppState>) -> Result<Json<Vec<Fruit>>, AppError> {
    state.fruits.get_all_fruits().await.map(Json)
}

async fn get_one(State(state): State<AppState>, Path(name): Path<String>) -> Result<Json<Fruit>, AppError> {
    state.fruits.get_fruit_by_name(&name).await.map(Json)
}

async fn create(
    State(state): State<AppState>,
    body: Result<Json<NewFruit>, JsonRejection>,
) -> Result<Json<Fruit>, AppError> {
    let Json(new) = body?;
    if new.name.trim().is_empty() {
        return Err(AppError::BadRequest);
    }
    state.fruits.create_fruit(new).await.map(Json)
}

async fn replace_prices(
    _: Authorized,
    State(state): State<AppState>,
    Path(name): Path<String>,
    body: Result<Json<Vec<NewPrice>>, JsonRejection>,
) -> Result<Json<Fruit>, AppError> {
    let Json(prices) = body?;
    if prices.iter().any(|new| new.price.is_sign_negative() && !new.price.is_zero()) {
        return Err(AppError::BadRequest);
    }
    state.fruits.replace_prices(&name, &prices).await.map(Json)
}

async fn ready(State(state): State<AppState>) -> StatusCode {
    match timeout(Duration::from_secs(1), state.fruits.check_database()).await {
        Ok(Ok(())) => StatusCode::OK,
        _ => StatusCode::SERVICE_UNAVAILABLE,
    }
}

async fn stopped() {
    let mut terminate = signal(SignalKind::terminate()).expect("the signal handler can be installed");
    tokio::select! {
        _ = terminate.recv() => {}
        _ = tokio::signal::ctrl_c() => {}
    }
}

#[tokio::main]
async fn main() -> Result<(), Error> {
    let settings = Settings::from_env()?;
    let traces = telemetry::start(settings.sampler_ratio)?;

    let mut database = Config::new();
    database.url = Some(settings.database_url.clone());
    let wait = Some(Duration::from_secs(5));
    let timeouts = Timeouts { wait, create: wait, recycle: wait };
    database.pool = Some(PoolConfig { max_size: settings.pool_size, timeouts, ..Default::default() });
    let pool = database.create_pool(Some(Runtime::Tokio1), NoTls)?;
    drop(pool.get().await?); // One connection is open before the first request, as in userver.

    let state = AppState { fruits: FruitService::new(pool), tokens: Arc::new(TokenCheck::new(&settings)?) };
    let app = Router::new()
        .route("/fruits", get(get_all).post(create))
        .route("/fruits/{name}", get(get_one))
        .route("/fruits/{name}/prices", put(replace_prices))
        .layer(OtelAxumLayer::default())
        .route("/health/live", get(StatusCode::OK))
        .route("/health/ready", get(ready))
        .with_state(state);

    let listener = TcpListener::bind(("0.0.0.0", settings.port)).await?;
    tracing::info!(port = settings.port, "listening");
    axum::serve(listener, app).with_graceful_shutdown(stopped()).await?;
    traces.shutdown()?;
    Ok(())
}
