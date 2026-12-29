use std::{env, fmt::Display, fs, str::FromStr};

pub type Error = Box<dyn std::error::Error + Send + Sync>;

pub struct Settings {
    pub port: u16,
    pub database_url: String,
    pub pool_size: usize,
    pub token_issuer: String,
    pub token_audience: String,
    pub token_public_key: Vec<u8>,
    pub sampler_ratio: f64,
}

impl Settings {
    pub fn from_env() -> Result<Self, Error> {
        // The OpenTelemetry crates read these two by themselves, and fall back to a default without a word.
        text("OTEL_SERVICE_NAME")?;
        text("OTEL_EXPORTER_OTLP_ENDPOINT")?;
        Ok(Self {
            port: parsed("PORT")?,
            database_url: text("DATABASE_URL")?,
            pool_size: parsed("DATABASE_POOL_SIZE")?,
            token_issuer: text("TOKEN_ISSUER")?,
            token_audience: text("TOKEN_AUDIENCE")?,
            token_public_key: fs::read(text("TOKEN_PUBLIC_KEY_FILE")?)?,
            sampler_ratio: parsed("OTEL_TRACES_SAMPLER_ARG")?,
        })
    }
}

fn text(name: &str) -> Result<String, Error> {
    env::var(name).map_err(|error| format!("setting {name}: {error}").into())
}

fn parsed<T: FromStr<Err: Display>>(name: &str) -> Result<T, Error> {
    text(name)?.parse().map_err(|error| format!("setting {name}: {error}").into())
}
