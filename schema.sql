CREATE TABLE IF NOT EXISTS logs (
    id SERIAL PRIMARY KEY,
    temp NUMERIC NOT NULL,
    humidity NUMERIC NOT NULL,
    device_id VARCHAR(255) NOT NULL,
    created_at TIMESTAMP WITH TIME ZONE DEFAULT CURRENT_TIMESTAMP
);

-- Optional: Create an index on created_at to speed up your history queries
CREATE INDEX IF NOT EXISTS idx_logs_created_at ON logs(created_at DESC);

